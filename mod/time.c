/* ****************************************************************************
 *  time.c -- TIME: show the current time, as a loadable PROGRAM (C:\DOS\TIME.COM).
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
    os->puts("Current time is ");
    two_digits(tm[3]);
    os->putc(':');
    two_digits(tm[4]);
    os->putc(':');
    two_digits(tm[5]);
    os->putc('\n');
}
