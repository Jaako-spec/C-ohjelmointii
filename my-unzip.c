#include <stdint.h>
#include <stdio.h>

int main(int argc, char *argv[])
{
    if (argc < 2) {
        printf("my-unzip: file1 [file2 ...]\n");
        return 1;
    }

    for (int i = 1; i < argc; i++) {
        FILE *fp = fopen(argv[i], "rb");
        if (fp == NULL) {
            printf("my-unzip: cannot open file\n");
            return 1;
        }

        int32_t count;
        char c;
        while (fread(&count, sizeof(count), 1, fp) == 1 &&
               fread(&c, sizeof(c), 1, fp) == 1) {
            for (int32_t j = 0; j < count; j++) {
                printf("%c", c);
            }
        }

        fclose(fp);
    }

    return 0;
}
