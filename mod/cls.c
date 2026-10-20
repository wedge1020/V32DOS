/* ****************************************************************************
 *  cls.c -- CLS: clear the screen, as a loadable PROGRAM (C:\DOS\CLS.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    os->cls();
}
