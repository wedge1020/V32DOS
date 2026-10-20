/* ****************************************************************************
 *  date.c -- DATE: show the current date, as a loadable PROGRAM (C:\DOS\DATE.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

static void two_digits(int n)
{
    if (n < 10)
        os->putc('0');
    os->putd(n);
}

void main(void)
{
    int tm[6];

    os->get_time(tm);
    os->puts("Current date is ");
    two_digits(tm[1]);
    os->putc('-');
    two_digits(tm[2]);
    os->putc('-');
    os->putd(tm[0]);
    os->putc('\n');
}
