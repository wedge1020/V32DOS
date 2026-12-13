/* ****************************************************************************
 *  fc.c -- FC: compare two files, as a PROGRAM (C:\DOS\FC.COM).
 *
 *    FC [/B] [/C] [/N] file1 file2
 *
 *  Text mode (the default) compares the files line by line and shows each group of differing lines MS-DOS style:
 *  the last line that matched, the lines that differ, and the first line that matches again, first from file1 and
 *  then from file2:
 *
 *      Comparing files A.TXT and B.TXT
 *      ***** A.TXT
 *      one
 *      two
 *      three
 *      ***** B.TXT
 *      one
 *      TWO
 *      three
 *      *****
 *
 *  After a difference the files are matched up again at the nearest place where two lines in a row agree (the
 *  search looks 50 lines ahead in each file; if it finds nothing, "Resync failed" ends the comparison). At most
 *  20 groups are shown. /C ignores case, /N numbers the lines.
 *
 *  /B compares word by word, whatever the contents, and shows each difference as  offset: value1 value2  in hex
 *  (a byte of a text file, a word of a word-volume binary: what the file system hands out as one character);
 *  at most 20 are shown; a file that is longer than the other says so.
 *
 *  Exit status (IF ERRORLEVEL): 0 the files are the same, 1 they differ, 2 a file cannot be read or the line is wrong.
 *  The two files are held in memory (a file that does not fit says "Out of memory": use /B, which does not need to).
 * ****************************************************************************/

#include "dosmod.h"

#define MAXGROUPS 20            /* differences shown */
#define WINDOW    50            /* how far ahead a resync looks, in lines of each file */

static int nocase;              /* /C */
static int numbers;             /* /N */

/* a file in memory: its text with each line ended by a NUL (CRs dropped), and where each line starts */
struct text {
    char *buf;
    int  *start;
    int   lines;
};

/* load the open file h; 0 if memory is short */
static int load(int h, struct text *t)
{
    int size = os->fsize(h), i, c, n = 0, nl = 0;

    t->buf = (char *)os->malloc(size + 2);
    if (t->buf == 0)
        return 0;
    for (i = 0; i < size; i++) {
        c = os->fgetc(h);
        if (c < 0)
            break;
        if (c == 13)
            continue;
        if (c == 10) {
            nl++;
            c = 0;
        }
        t->buf[n] = c;
        n++;
    }
    if (n > 0 && t->buf[n - 1] != '\0') {         /* a last line with no line end */
        t->buf[n] = '\0';
        n++;
    }
    t->start = (int *)os->malloc(nl + 2);
    if (t->start == 0) {
        os->free(t->buf);
        return 0;
    }
    t->lines = 0;
    for (i = 0; i < n; i++)
        if (i == 0 || t->buf[i - 1] == '\0') {
            t->start[t->lines] = i;
            t->lines++;
        }
    return 1;
}

static void unload(struct text *t)
{
    os->free(t->buf);
    os->free(t->start);
}

/* are line i of a and line j of b the same */
static int same(struct text *a, int i, struct text *b, int j)
{
    char *x = a->buf + a->start[i];
    char *y = b->buf + b->start[j];
    int k = 0, p, q;

    for (;;) {
        p = x[k];
        q = y[k];
        if (nocase) {
            p = upch(p);
            q = upch(q);
        }
        if (p != q)
            return 0;
        if (p == 0)
            return 1;
        k++;
    }
}

/* do the files agree again from line i of a and line j of b: two lines in a row, or both end there */
static int agree(struct text *a, int i, struct text *b, int j)
{
    int k;

    for (k = 0; k < 2; k++) {
        if (i + k >= a->lines || j + k >= b->lines)
            return i + k >= a->lines && j + k >= b->lines;
        if (!same(a, i + k, b, j + k))
            return 0;
    }
    return 1;
}

/* lines from..to-1 of t (from < 0 is skipped), each with its number under /N */
static void show(struct text *t, int from, int to)
{
    int i;

    for (i = from; i < to; i++) {
        if (i < 0 || i >= t->lines)
            continue;
        if (numbers) {
            os->putd(i + 1);
            os->puts(":  ");
        }
        os->puts(t->buf + t->start[i]);
        os->putc('\n');
    }
}

/* print n in hex, at least two digits */
static void hex(int n)
{
    int shift = 28, started = 0, d;

    for (; shift >= 0; shift -= 4) {
        d = (n >> shift) & 15;
        if (d == 0 && !started && shift >= 8)
            continue;
        started = 1;
        os->putc(d < 10 ? '0' + d : 'A' + d - 10);
    }
}

static void hex8(int n)
{
    int shift;
    int d;

    for (shift = 28; shift >= 0; shift -= 4) {
        d = (n >> shift) & 15;
        os->putc(d < 10 ? '0' + d : 'A' + d - 10);
    }
}

/* the word at a[i] into out; the index after it */
static int word(char *a, int i, char *out)
{
    int n = 0;

    while (a[i] != '\0' && a[i] != ' ' && a[i] != '\t') {
        if (n < DOS_LINE_MAX - 1) {
            out[n] = a[i];
            n++;
        }
        i++;
    }
    out[n] = '\0';
    return i;
}

static void usage(void)
{
    os->puts("Compares two files and shows the differences.\n\n"
             "FC [/B] [/C] [/N] file1 file2\n\n"
             "  /B  Compare word by word (binary): offset and the two values, in hex\n"
             "  /C  Ignore the case of letters\n"
             "  /N  Show line numbers\n");
}

void main(void)
{
    char name1[DOS_LINE_MAX];
    char name2[DOS_LINE_MAX];
    char arg[DOS_LINE_MAX];
    char *a = os->args;
    struct text t1, t2;
    int binary = 0, i = 0, names = 0, c, h1, h2, diffs = 0;
    int x, y, k, p, q, di, dj, fi, fj, total, found, n1, n2, ctx;

    nocase = 0;
    numbers = 0;
    name1[0] = '\0';
    name2[0] = '\0';
    for (;;) {
        while (a[i] == ' ' || a[i] == '\t')
            i++;
        if (a[i] == '\0')
            break;
        if (a[i] == '/') {
            c = upch(a[i + 1]);
            if (c == '?') {
                usage();
                return;
            }
            if ((c != 'B' && c != 'C' && c != 'N') ||
                (a[i + 2] != '\0' && a[i + 2] != ' ' && a[i + 2] != '\t')) {
                os->puts("FC: invalid switch\n");
                os->set_errorlevel(2);
                return;
            }
            if (c == 'B')
                binary = 1;
            else if (c == 'C')
                nocase = 1;
            else
                numbers = 1;
            i += 2;
            continue;
        }
        i = word(a, i, arg);
        if (names == 0)
            scopy(name1, arg);
        else if (names == 1)
            scopy(name2, arg);
        names++;
    }
    if (names != 2) {
        os->puts(names < 2 ? "FC: needs two file names\n" : "FC: too many file names\n");
        usage();
        os->set_errorlevel(2);
        return;
    }
    h1 = os->fopen(name1, 0);
    if (h1 < 0) {
        os->puts("FC: cannot open ");
        os->puts(name1);
        os->puts(" - ");
        os->print_error();
        os->set_errorlevel(2);
        return;
    }
    h2 = os->fopen(name2, 0);
    if (h2 < 0) {
        os->fclose(h1);
        os->puts("FC: cannot open ");
        os->puts(name2);
        os->puts(" - ");
        os->print_error();
        os->set_errorlevel(2);
        return;
    }
    os->puts("Comparing files ");
    os->puts(name1);
    os->puts(" and ");
    os->puts(name2);
    os->putc('\n');

    if (binary) {
        n1 = os->fsize(h1);
        n2 = os->fsize(h2);
        for (k = 0; k < n1 && k < n2; k++) {
            p = os->fgetc(h1);
            q = os->fgetc(h2);
            if (p == q)
                continue;
            diffs++;
            if (diffs > MAXGROUPS) {
                os->puts("More than 20 differences: stopped\n");
                break;
            }
            hex8(k);
            os->puts(": ");
            hex(p);
            os->putc(' ');
            hex(q);
            os->putc('\n');
            if ((k & 255) == 0 && os->breakhit())
                break;
        }
        if (diffs <= MAXGROUPS && n1 != n2) {
            os->puts("FC: ");
            os->puts(n1 > n2 ? name1 : name2);
            os->puts(" is longer than ");
            os->puts(n1 > n2 ? name2 : name1);
            os->putc('\n');
            diffs++;
        }
        os->fclose(h1);
        os->fclose(h2);
        if (diffs == 0)
            os->puts("FC: no differences encountered\n");
        os->set_errorlevel(diffs > 0 ? 1 : 0);
        return;
    }

    if (!load(h1, &t1)) {
        os->fclose(h1);
        os->fclose(h2);
        os->puts("Out of memory\n");
        os->set_errorlevel(2);
        return;
    }
    if (!load(h2, &t2)) {
        unload(&t1);
        os->fclose(h1);
        os->fclose(h2);
        os->puts("Out of memory\n");
        os->set_errorlevel(2);
        return;
    }
    os->fclose(h1);
    os->fclose(h2);

    x = 0;
    y = 0;
    while (x < t1.lines || y < t2.lines) {
        if (x < t1.lines && y < t2.lines && same(&t1, x, &t2, y)) {
            x++;
            y++;
            continue;
        }
        /* a difference: the nearest place (fewest lines skipped in all) where the files agree again */
        found = 0;
        fi = 0;
        fj = 0;
        for (total = 0; total <= 2 * WINDOW && !found; total++)
            for (di = 0; di <= total && !found; di++) {
                dj = total - di;
                if (di > WINDOW || dj > WINDOW)
                    continue;
                if (agree(&t1, x + di, &t2, y + dj)) {
                    found = 1;
                    fi = di;
                    fj = dj;
                }
            }
        di = fi;
        dj = fj;
        diffs++;
        if (diffs > MAXGROUPS) {
            os->puts("More than 20 differences: stopped\n");
            break;
        }
        if (!found) {
            os->puts("***** ");
            os->puts(name1);
            os->putc('\n');
            show(&t1, x - 1, x + WINDOW);
            os->puts("***** ");
            os->puts(name2);
            os->putc('\n');
            show(&t2, y - 1, y + WINDOW);
            os->puts("*****\n\nResync failed. Files are too different.\n");
            break;
        }
        ctx = 1;
        os->puts("***** ");
        os->puts(name1);
        os->putc('\n');
        show(&t1, x - ctx, x + di + 1);
        os->puts("***** ");
        os->puts(name2);
        os->putc('\n');
        show(&t2, y - ctx, y + dj + 1);
        os->puts("*****\n\n");
        x += di;
        y += dj;
        if (os->breakhit())
            break;
    }
    unload(&t1);
    unload(&t2);
    if (diffs == 0)
        os->puts("FC: no differences encountered\n");
    os->set_errorlevel(diffs > 0 ? 1 : 0);
}
