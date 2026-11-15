/* api.c -- a sample for CC (C:\CC\API.C): a program that uses the V32DOS API beyond the screen.
 * It writes a file, reads it back, counts its lines, deletes it and says how much heap there is.
 *     COPY C:\CC\API.C MEM:      CC API.C      API
 * A module has no C library: everything comes through `os` (C:\INC\DOSAPI.H). */
#include "dosmod.h"

static char *lines[3] = { "one\n", "two\n", "three\n" };
static char name[] = "APITEST.TMP";

static int write_file(void)
{
    int h = os->fopen(name, 1), i, k;

    if (h < 0)
        return -1;
    for (i = 0; i < 3; i++)
        for (k = 0; lines[i][k]; k++)
            os->fputc(h, lines[i][k]);
    return os->fclose(h);
}

void main(void)
{
    int h, c, n = 0, bytes = 0, largest;

    if (write_file() < 0) {
        os->puts("API: cannot write here\n");
        os->set_errorlevel(1);
        return;
    }
    h = os->fopen(name, 0);
    while ((c = os->fgetc(h)) >= 0) {
        bytes++;
        if (c == '\n')
            n++;
    }
    os->fclose(h);
    os->delete(name);
    os->puts("wrote and read back ");
    os->putd(bytes);
    os->puts(" characters in ");
    os->putd(n);
    os->puts(" lines; the file is ");
    os->puts(os->exists(name) ? "still there\n" : "gone again\n");
    os->heap_info(0, 0, 0, 0, &largest);
    os->puts(largest > 100000 ? "plenty of heap\n" : "little heap\n");
}
