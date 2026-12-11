#define _POSIX_C_SOURCE 200809L /* getline() */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

/* Yksi rivi. Lista rakennetaan alkuun lisaten, joten se on valmiiksi kaanteinen */
typedef struct Line {
    char *text;
    size_t length;
    struct Line *next;
} Line;

static FILE *open_file(const char *path, const char *mode)
{
    FILE *fp = fopen(path, mode);
    if (fp == NULL) {
        fprintf(stderr, "reverse: cannot open file '%s'\n", path);
        exit(1);
    }
    return fp;
}

/* Sama tiedosto myos silloin, kun polut ovat erilaiset (esim. linkki) */
static int same_file(const char *a, const char *b)
{
    struct stat sa, sb;

    if (strcmp(a, b) == 0) {
        return 1;
    }
    return stat(a, &sa) == 0 && stat(b, &sb) == 0 &&
           sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

static Line *read_lines(FILE *in)
{
    Line *head = NULL;
    char *buffer = NULL;
    size_t capacity = 0;
    ssize_t length;

    while ((length = getline(&buffer, &capacity, in)) != -1) {
        Line *line = malloc(sizeof(*line));
        char *text = malloc((size_t)length);
        if (line == NULL || text == NULL) {
            fprintf(stderr, "reverse: malloc failed\n");
            exit(1);
        }
        memcpy(text, buffer, (size_t)length);

        line->text = text;
        line->length = (size_t)length;
        line->next = head;
        head = line;
    }

    /* getline() palauttaa -1 myos virheen sattuessa, ei vain lopussa */
    if (!feof(in)) {
        fprintf(stderr, "reverse: read failed\n");
        exit(1);
    }

    free(buffer);
    return head;
}

static void write_lines(FILE *out, Line *line)
{
    while (line != NULL) {
        fwrite(line->text, 1, line->length, out);
        /* Syotteen viimeiselta rivilta voi puuttua rivinvaihto */
        if (line->text[line->length - 1] != '\n') {
            fputc('\n', out);
        }

        Line *next = line->next;
        free(line->text);
        free(line);
        line = next;
    }
}

int main(int argc, char *argv[])
{
    FILE *in = stdin;
    FILE *out = stdout;

    if (argc > 3) {
        fprintf(stderr, "usage: reverse <input> <output>\n");
        exit(1);
    }
    if (argc == 3 && same_file(argv[1], argv[2])) {
        fprintf(stderr, "reverse: input and output file must differ\n");
        exit(1);
    }
    if (argc >= 2) {
        in = open_file(argv[1], "r");
    }

    Line *lines = read_lines(in);

    /* Tulostiedosto avataan vasta, kun syote on luettu onnistuneesti */
    if (argc == 3) {
        out = open_file(argv[2], "w");
    }

    write_lines(out, lines);

    if (fflush(out) != 0 || ferror(out)) {
        fprintf(stderr, "reverse: write failed\n");
        exit(1);
    }

    if (in != stdin) {
        fclose(in);
    }
    if (out != stdout) {
        fclose(out);
    }
    return 0;
}
