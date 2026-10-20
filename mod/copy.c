/* ****************************************************************************
 *  copy.c -- COPY: copy a file, as a loadable PROGRAM (C:\DOS\COPY.COM).
 *  The built-in command in src/cmds.c does the same; see docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    char src[DOS_LINE_MAX];
    char dst[DOS_LINE_MAX];
    char p1[DOS_MAX_PATH];
    char p2[DOS_MAX_PATH];
    char *t = os->args;
    int d1, d2, h1, h2, c, n, fail, i = 0, j = 0;

    /* the two arguments: the first word, then the rest of the line */
    while (t[i] != '\0' && t[i] != ' ' && t[i] != '\t') {
        if (j < DOS_LINE_MAX - 1) {
            src[j] = t[i];
            j++;
        }
        i++;
    }
    src[j] = '\0';
    while (t[i] == ' ' || t[i] == '\t')
        i++;
    j = 0;
    while (t[i] != '\0') {
        if (j < DOS_LINE_MAX - 1) {
            dst[j] = t[i];
            j++;
        }
        i++;
    }
    dst[j] = '\0';
    if (src[0] == '\0' || dst[0] == '\0') {
        os->puts("Usage: COPY source destination\n");
        return;
    }
    if (!os->parse_path(p1, &d1, src)) {
        os->print_error();
        return;
    }
    if (!os->parse_path(p2, &d2, dst)) {
        os->print_error();
        return;
    }
    if (d1 == d2 && streq(p1, p2)) {
        os->puts("File cannot be copied onto itself\n");
        return;
    }
    h1 = os->fopen(src, 0);
    if (h1 < 0) {
        os->print_error();
        return;
    }
    h2 = os->fopen(dst, 1);
    if (h2 < 0) {
        os->fclose(h1);
        os->print_error();
        return;
    }
    n = 0;
    fail = 0;
    for (;;) {
        c = os->fgetc(h1);
        if (c < 0)
            break;
        if (os->fputc(h2, c) < 0) {
            fail = 1;
            break;
        }
        n++;
    }
    os->fclose(h1);
    if (os->fclose(h2) < 0)
        fail = 1;
    if (fail) {
        os->print_error();
        return;
    }
    os->puts("    ");
    os->putd(n);
    os->puts(" byte(s) copied\n");
}
