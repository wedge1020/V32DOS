/* ****************************************************************************
 *  rd.c -- RD: remove an empty directory, as a loadable PROGRAM (C:\DOS\RD.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    if (os->args[0] == '\0') {
        os->puts("Directory name required:  RD dirname\n");
        return;
    }
    if (os->rmdir(os->args) < 0)
        os->print_error();
}
