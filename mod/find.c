/* ****************************************************************************
 *  find.c -- FIND: show the lines of the input that contain a text, as a PROGRAM (C:\DOS\FIND.COM).
 *
 *    FIND [/V] [/I] [/C] [/N] "text" [file]
 *
 *  Reads the file, or else the standard input (TYPE FILE | FIND "x", FIND "x" < FILE). /V shows the lines that
 *  do NOT contain the text, /I ignores case, /C only counts the lines, /N numbers them. The exit status
 *  (IF ERRORLEVEL 1) is 1 when no line matched.
 * ****************************************************************************/

#include "dosmod.h"

static int has(char *line, char *text, int nocase)
{
    int i, j, a, b;

    for (i = 0; line[i] != '\0' || text[0] == '\0'; i++) {
        for (j = 0; text[j] != '\0'; j++) {
            a = line[i + j];
            b = text[j];
            if (nocase) {
                a = upch(a);
                b = upch(b);
            }
            if (a != b)
                break;
        }
        if (text[j] == '\0')
            return 1;
        if (line[i] == '\0')
            break;
    }
    return 0;
}

/* the word at a[i] (in "quotes" or up to a blank) into out; the index after it */
static int word(char *a, int i, char *out)
{
    int n = 0, quoted = a[i] == '"';

    if (quoted)
        i++;
    while (a[i] != '\0' && (quoted ? a[i] != '"' : (a[i] != ' ' && a[i] != '\t'))) {
        if (n < DOS_LINE_MAX - 1) {
            out[n] = a[i];
            n++;
        }
        i++;
    }
    out[n] = '\0';
    if (quoted && a[i] == '"')
        i++;
    return i;
}

void main(void)
{
    char text[DOS_LINE_MAX];
    char fname[DOS_LINE_MAX];
    char line[DOS_LINE_MAX];
    char *a = os->args;
    int invert = 0, nocase = 0, count = 0, number = 0;
    int i = 0, n, h = -1, c, matched = 0, lineno = 0, have_text = 0;

    text[0] = '\0';
    fname[0] = '\0';
    for (;;) {
        while (a[i] == ' ' || a[i] == '\t')
            i++;
        if (a[i] == '\0')
            break;
        if (a[i] == '/') {
            c = upch(a[i + 1]);
            if (c == 'V')
                invert = 1;
            else if (c == 'I')
                nocase = 1;
            else if (c == 'C')
                count = 1;
            else if (c == 'N')
                number = 1;
            else {
                os->puts("Invalid switch\n");
                os->set_errorlevel(2);
                return;
            }
            i += 2;
            continue;
        }
        if (!have_text) {
            i = word(a, i, text);
            have_text = 1;
        } else {
            i = word(a, i, fname);
        }
    }
    if (!have_text) {
        os->puts("Syntax:  FIND [/V] [/I] [/C] [/N] \"text\" [file]\n");
        os->set_errorlevel(2);
        return;
    }
    if (fname[0] != '\0') {
        h = os->fopen(fname, 0);
        if (h < 0) {
            os->print_error();
            os->set_errorlevel(2);
            return;
        }
    } else if (!os->stdin_redirected()) {
        os->puts("No input: FIND \"text\" file, or use  < file  or  a | FIND \"text\"\n");
        os->set_errorlevel(2);
        return;
    }
    for (;;) {
        if (h >= 0) {                       /* a file: a line at a time */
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
        lineno++;
        if (has(line, text, nocase) == !invert) {
            matched++;
            if (!count) {
                if (number) {
                    os->puts("[");
                    os->putd(lineno);
                    os->puts("]");
                }
                os->puts(line);
                os->putc('\n');
            }
        }
    }
    if (h >= 0)
        os->fclose(h);
    if (count) {
        os->putd(matched);
        os->putc('\n');
    }
    if (matched == 0)
        os->set_errorlevel(1);
}
