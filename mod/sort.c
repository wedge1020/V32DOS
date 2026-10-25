/* ****************************************************************************
 *  sort.c -- SORT: show the lines of the input in order, as a PROGRAM (C:\DOS\SORT.COM).
 *
 *    SORT [/R] [file]
 *
 *  Reads the file, or else the standard input (DIR | SORT, SORT < FILE). /R sorts backwards. Upper and lower
 *  case sort together. The lines are kept in memory (as many as fit).
 * ****************************************************************************/

#include "dosmod.h"

static int before(char *a, char *b)
{
    int i = 0, x, y;

    for (;;) {
        x = upch(a[i]);
        y = upch(b[i]);
        if (x != y)
            return x < y;
        if (x == '\0')
            return 0;
        i++;
    }
}

void main(void)
{
    char fname[DOS_LINE_MAX];
    char line[DOS_LINE_MAX];
    char **lines;
    char *copy;
    char *a = os->args;
    int reverse = 0, i = 0, n, h = -1, c, count = 0, max = 400, j, k, gap;
    char *t;

    fname[0] = '\0';
    for (;;) {
        while (a[i] == ' ' || a[i] == '\t')
            i++;
        if (a[i] == '\0')
            break;
        if (a[i] == '/') {
            if (upch(a[i + 1]) != 'R') {
                os->puts("Invalid switch\n");
                os->set_errorlevel(2);
                return;
            }
            reverse = 1;
            i += 2;
            continue;
        }
        n = 0;
        while (a[i] != '\0' && a[i] != ' ' && a[i] != '\t') {
            if (n < DOS_LINE_MAX - 1) {
                fname[n] = a[i];
                n++;
            }
            i++;
        }
        fname[n] = '\0';
    }
    if (fname[0] != '\0') {
        h = os->fopen(fname, 0);
        if (h < 0) {
            os->print_error();
            os->set_errorlevel(2);
            return;
        }
    } else if (!os->stdin_redirected()) {
        os->puts("No input: SORT file, or use  < file  or  a | SORT\n");
        os->set_errorlevel(2);
        return;
    }
    lines = (char **)os->malloc(max);
    if (lines == 0) {
        os->puts("Out of memory\n");
        os->set_errorlevel(2);
        return;
    }
    for (;;) {
        if (h >= 0) {
            n = 0;
            for (;;) {
                c = os->fgetc(h);
                if (c < 0) {
                    if (n == 0)
                        n = -1;
                    break;
                }
                c &= 255;
                if (c == 10)
                    break;
                if (c != 13 && n < DOS_LINE_MAX - 1) {
                    line[n] = c;
                    n++;
                }
            }
            if (n < 0)
                break;
            line[n] = '\0';
        } else if (os->getline(line, DOS_LINE_MAX) < 0) {
            break;
        }
        if (count >= max) {
            os->puts("Too many lines (400 at most)\n");
            os->set_errorlevel(2);
            break;
        }
        copy = (char *)os->malloc(slen(line) + 1);
        if (copy == 0) {
            os->puts("Out of memory\n");
            os->set_errorlevel(2);
            break;
        }
        scopy(copy, line);
        lines[count] = copy;
        count++;
    }
    if (h >= 0)
        os->fclose(h);
    /* a shell sort (stable enough for lines; no recursion, no library) */
    for (gap = count / 2; gap > 0; gap = gap / 2)
        for (j = gap; j < count; j++) {
            t = lines[j];
            for (k = j; k >= gap; k -= gap) {
                if (reverse ? before(lines[k - gap], t)
                            : before(t, lines[k - gap]))
                    lines[k] = lines[k - gap];
                else
                    break;
            }
            lines[k] = t;
        }
    for (j = 0; j < count; j++) {
        os->puts(lines[j]);
        os->putc('\n');
    }
    for (j = 0; j < count; j++)
        os->free(lines[j]);
    os->free(lines);
}
