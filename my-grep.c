#define _POSIX_C_SOURCE 200809L /* getline() */

#include <stdio.h>
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

static void grep_stream(FILE *fp, const char *term, char **line, size_t *capacity)
{
    while (getline(line, capacity, fp) != -1) {
        if (strstr(*line, term) != NULL) {
            printf("%s", *line);
        }
    }
}

int main(int argc, char *argv[])
{
    char *line = NULL;
    size_t capacity = 0;

    if (argc < 2) {
        printf("my-grep: searchterm [file ...]\n");
        return 1;
    }

    if (argc == 2) {
        /* Ei tiedostoja: luetaan standardisyotteesta */
        grep_stream(stdin, argv[1], &line, &capacity);
    } else {
        for (int i = 2; i < argc; i++) {
            FILE *fp = fopen(argv[i], "r");
            if (fp == NULL) {
                printf("my-grep: cannot open file\n");
                free(line);
                return 1;
            }
            grep_stream(fp, argv[1], &line, &capacity);
            fclose(fp);
        }
    }

    free(line);
    return 0;
}
