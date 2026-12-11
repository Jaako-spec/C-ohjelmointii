#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    char buffer[4096];

    /* Jos tiedostoja ei anneta, silmukkaa ei suoriteta ja palautetaan 0 */
    for (int i = 1; i < argc; i++) {
        FILE *fp = fopen(argv[i], "r");
        if (fp == NULL) {
            printf("my-cat: cannot open file\n");
            exit(1);
        }

        while (fgets(buffer, sizeof(buffer), fp) != NULL) {
            printf("%s", buffer);
        }

        fclose(fp);
    }

    return 0;
}
