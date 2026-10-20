/* ****************************************************************************
 *  ren.c -- REN: rename a file, as a loadable PROGRAM (C:\DOS\REN.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    char *t = os->args;
    char oldname[DOS_LINE_MAX];
    char newname[DOS_LINE_MAX];
    int i = 0, j = 0;

    while (t[i] != '\0' && t[i] != ' ' && t[i] != '\t') {
        if (j < DOS_LINE_MAX - 1) {
            oldname[j] = t[i];
            j++;
        }
        i++;
    }
    oldname[j] = '\0';
    while (t[i] == ' ' || t[i] == '\t')
        i++;
    j = 0;
    while (t[i] != '\0') {
        if (j < DOS_LINE_MAX - 1) {
            newname[j] = t[i];
            j++;
        }
        i++;
    }
    newname[j] = '\0';
    if (oldname[0] == '\0' || newname[0] == '\0') {
        os->puts("Usage: REN oldname newname\n");
        return;
    }
    if (os->rename(oldname, newname) < 0)
        os->print_error();
}
