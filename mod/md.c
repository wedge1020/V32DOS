/* ****************************************************************************
 *  md.c -- MD: make a directory, as a loadable PROGRAM (C:\DOS\MD.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    if (os->args[0] == '\0') {
        os->puts("Directory name required:  MD dirname\n");
        return;
    }
    if (os->mkdir(os->args) < 0)
        os->print_error();
}
