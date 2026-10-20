/* ****************************************************************************
 *  echo.c -- ECHO: print the rest of the line, as a loadable PROGRAM (C:\DOS\ECHO.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    if (os->args[0] != '\0')
        os->puts(os->args);
    os->putc('\n');
}
