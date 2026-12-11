/*
 * pzip: rinnakkainen run-length-pakkaaja.
 *
 * Syotetiedostot kuvataan muistiin (mmap) ja jaetaan paloihin. Tyosaikeet
 * pakkaavat paloja sita mukaa kuin vapautuvat, ja paasaie kirjoittaa
 * valmiit palat jarjestyksessa ja yhdistaa palojen rajoille osuvat jaksot.
 */
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <unistd.h>

#define CHUNK_SIZE (1024 * 1024)
#define RECORD_SIZE 5 /* 4 tavun lukumaara + 1 merkki */

typedef struct {
    const unsigned char *data; /* palan alku muistiin kuvatussa tiedostossa */
    size_t length;
    unsigned char *out;        /* pakatut 5 tavun tietueet */
    size_t records;
    int done;
} Chunk;

static Chunk *chunks = NULL;
static size_t chunk_count = 0;
static size_t chunk_capacity = 0;

/* Saikeiden yhteinen tila, suojattu lukolla */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t chunk_done = PTHREAD_COND_INITIALIZER;
static pthread_cond_t space_free = PTHREAD_COND_INITIALIZER;
static size_t next_chunk = 0; /* seuraava pakattava pala */
static size_t written = 0;    /* kirjoitettujen palojen maara */
static size_t window = 0;     /* montako palaa voi olla kerralla kesken */

static void die(const char *message)
{
    printf("pzip: %s\n", message);
    exit(1);
}

static void add_chunk(const unsigned char *data, size_t length)
{
    if (chunk_count == chunk_capacity) {
        chunk_capacity = (chunk_capacity == 0) ? 64 : chunk_capacity * 2;
        chunks = realloc(chunks, chunk_capacity * sizeof(*chunks));
        if (chunks == NULL) {
            die("out of memory");
        }
    }
    chunks[chunk_count++] = (Chunk){ .data = data, .length = length };
}

/* Kuvaa tiedoston muistiin ja jakaa sen paloihin */
static void map_file(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        die("cannot open file");
    }

    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        die("cannot read file");
    }

    size_t size = (size_t)st.st_size;
    if (size > 0) { /* tyhjaa tiedostoa ei voi kuvata muistiin */
        unsigned char *data = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (data == MAP_FAILED) {
            die("cannot map file");
        }
        for (size_t offset = 0; offset < size; offset += CHUNK_SIZE) {
            size_t left = size - offset;
            add_chunk(data + offset, left < CHUNK_SIZE ? left : CHUNK_SIZE);
        }
    }

    close(fd); /* muistikuvaus pysyy voimassa */
}

static void put_record(unsigned char *dest, int32_t count, unsigned char c)
{
    memcpy(dest, &count, sizeof(count));
    dest[sizeof(count)] = c;
}

static void compress_chunk(Chunk *chunk)
{
    /* Pahimmassa tapauksessa jokainen merkki on oma jaksonsa */
    unsigned char *out = malloc(chunk->length * RECORD_SIZE);
    if (out == NULL) {
        die("out of memory");
    }

    size_t records = 0;
    size_t i = 0;
    while (i < chunk->length) {
        unsigned char c = chunk->data[i];
        size_t start = i;
        while (i < chunk->length && chunk->data[i] == c) {
            i++;
        }
        put_record(out + records * RECORD_SIZE, (int32_t)(i - start), c);
        records++;
    }

    chunk->out = out;
    chunk->records = records;
}

static void *worker(void *arg)
{
    (void)arg;

    for (;;) {
        pthread_mutex_lock(&lock);
        /* Odotetaan, jos kirjoittaja on jaanyt liikaa jalkeen */
        while (next_chunk < chunk_count && next_chunk >= written + window) {
            pthread_cond_wait(&space_free, &lock);
        }
        if (next_chunk >= chunk_count) {
            pthread_mutex_unlock(&lock);
            return NULL;
        }
        Chunk *chunk = &chunks[next_chunk++];
        pthread_mutex_unlock(&lock);

        compress_chunk(chunk); /* varsinainen tyo ilman lukkoa */

        pthread_mutex_lock(&lock);
        chunk->done = 1;
        pthread_cond_signal(&chunk_done); /* vain paasaie odottaa tata */
        pthread_mutex_unlock(&lock);
    }
}

static void write_bytes(const unsigned char *data, size_t length)
{
    if (fwrite(data, 1, length, stdout) != length) {
        fprintf(stderr, "pzip: write error\n");
        exit(1);
    }
}

/* Kirjoittaa keskeneraisen jakson, tarvittaessa useana tietueena */
static void write_run(int64_t count, unsigned char c)
{
    unsigned char record[RECORD_SIZE];

    while (count > 0) {
        int32_t part = count > INT32_MAX ? INT32_MAX : (int32_t)count;
        put_record(record, part, c);
        write_bytes(record, RECORD_SIZE);
        count -= part;
    }
}

/* Kirjoittaa palat jarjestyksessa sita mukaa kuin ne valmistuvat */
static void write_output(void)
{
    int64_t run_count = 0; /* viimeinen jakso, joka voi viela jatkua */
    unsigned char run_char = 0;

    for (size_t i = 0; i < chunk_count; i++) {
        Chunk *chunk = &chunks[i];

        pthread_mutex_lock(&lock);
        while (!chunk->done) {
            pthread_cond_wait(&chunk_done, &lock);
        }
        pthread_mutex_unlock(&lock);

        int32_t count;
        memcpy(&count, chunk->out, sizeof(count));
        unsigned char c = chunk->out[sizeof(count)];

        /* Palan ensimmainen jakso voi jatkaa edellista */
        if (run_count > 0 && c == run_char) {
            run_count += count;
        } else {
            write_run(run_count, run_char);
            run_count = count;
            run_char = c;
        }

        if (chunk->records > 1) {
            write_run(run_count, run_char);
            /* Keskimmaiset tietueet voi kirjoittaa kerralla */
            write_bytes(chunk->out + RECORD_SIZE,
                        (chunk->records - 2) * RECORD_SIZE);

            const unsigned char *last =
                chunk->out + (chunk->records - 1) * RECORD_SIZE;
            memcpy(&count, last, sizeof(count));
            run_count = count;
            run_char = last[sizeof(count)];
        }

        free(chunk->out);

        pthread_mutex_lock(&lock);
        written++;
        pthread_cond_broadcast(&space_free);
        pthread_mutex_unlock(&lock);
    }

    write_run(run_count, run_char);

    if (fflush(stdout) != 0) {
        fprintf(stderr, "pzip: write error\n");
        exit(1);
    }
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        die("file1 [file2 ...]");
    }

    for (int i = 1; i < argc; i++) {
        map_file(argv[i]);
    }

    if (chunk_count == 0) {
        return 0; /* kaikki tiedostot olivat tyhjia */
    }

    /* Yksi saie jokaista prosessoria kohti, ei kuitenkaan enempaa kuin paloja */
    size_t threads = (size_t)get_nprocs();
    if (threads > chunk_count) {
        threads = chunk_count;
    }
    window = threads * 2;

    pthread_t *ids = malloc(threads * sizeof(*ids));
    if (ids == NULL) {
        die("out of memory");
    }

    for (size_t i = 0; i < threads; i++) {
        if (pthread_create(&ids[i], NULL, worker, NULL) != 0) {
            die("cannot create thread");
        }
    }

    write_output();

    for (size_t i = 0; i < threads; i++) {
        pthread_join(ids[i], NULL);
    }

    free(ids);
    free(chunks); /* muistikuvaukset vapautuvat ohjelman paattyessa */
    return 0;
}
