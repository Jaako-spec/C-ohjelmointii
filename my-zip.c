#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Kirjoittaa yhden jakson: 4 tavun kokonaisluku ja 1 merkki */
static void write_run(int32_t count, int c)
{
    char ch = (char)c;

    if (fwrite(&count, sizeof(count), 1, stdout) != 1 ||
        fwrite(&ch, sizeof(ch), 1, stdout) != 1) {
        fprintf(stderr, "my-zip: write error\n");
        exit(1);
    }
}

int main(int argc, char *argv[])
{
    int current = EOF;
    int32_t count = 0;

    if (argc < 2) {
        printf("my-zip: file1 [file2 ...]\n");
        return 1;
    }

    for (int i = 1; i < argc; i++) {
        FILE *fp = fopen(argv[i], "rb");
        if (fp == NULL) {
            printf("my-zip: cannot open file\n");
            return 1;
        }

        /* current ja count sailyvat, joten jakso voi jatkua seuraavaan tiedostoon */
        int c;
        while ((c = fgetc(fp)) != EOF) {
            if (c == current && count < INT32_MAX) {
                count++;
            } else {
                if (count > 0) {
                    write_run(count, current);
                }
                current = c;
                count = 1;
            }
        }

        fclose(fp);
    }

    if (count > 0) {
        write_run(count, current);
    }

    return 0;
}
