/* ****************************************************************************
 *  type.c -- TYPE: show a text file, as a loadable PROGRAM (C:\DOS\TYPE.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    int h, c, last, cr = 0;

    if (os->args[0] == '\0') {
        os->puts("File name required:  TYPE filename\n");
        return;
    }
    h = os->fopen(os->args, 0);
    if (h < 0) {
        os->print_error();
        return;
    }
    last = 0;
    for (;;) {
        c = os->fgetc(h);
        if (c < 0)
            break;
        c &= 255;
        if (c == 10 && cr) {                /* the LF of a CRLF: the CR already made the newline */
            cr = 0;
            continue;
        }
        cr = (c == 13);
        if (c == 13)
            c = 10;
        os->putc(c);
        if (c == 10) {
            os->flush();
            if (os->breakhit()) {           /* Ctrl-C */
                os->puts("^C\n");
                break;
            }
        }
        last = c;
    }
    os->fclose(h);
    if (last != 10)
        os->putc('\n');
}
