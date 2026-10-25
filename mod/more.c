/* ****************************************************************************
 *  more.c -- MORE: show the input a screenful at a time, as a PROGRAM (C:\DOS\MORE.COM).
 *
 *    MORE [file]
 *
 *  Reads the file, or else the standard input (TYPE FILE | MORE). After 23 lines it waits for a key
 *  (ESC stops). When the output is itself redirected (MORE < FILE > OUT) it is a plain copy.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    char fname[DOS_LINE_MAX];
    char line[DOS_LINE_MAX];
    char *a = os->args;
    int i = 0, n = 0, h = -1, c, shown = 0;

    while (a[i] == ' ' || a[i] == '\t')
        i++;
    while (a[i] != '\0' && n < DOS_LINE_MAX - 1) {
        fname[n] = a[i];
        n++;
        i++;
    }
    fname[n] = '\0';
    if (fname[0] != '\0') {
        h = os->fopen(fname, 0);
        if (h < 0) {
            os->print_error();
            os->set_errorlevel(1);
            return;
        }
    } else if (!os->stdin_redirected()) {
        os->puts("No input: MORE file, or use  < file  or  a | MORE\n");
        os->set_errorlevel(1);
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
        os->puts(line);
        os->putc('\n');
        shown++;
        if (shown >= 23 && os->output_is_screen()) {
            os->puts("-- More --");
            os->flush();
            c = os->getkey_tty();
            os->putc('\n');
            if (c == 27)
                break;
            shown = 0;
        }
    }
    if (h >= 0)
        os->fclose(h);
}
