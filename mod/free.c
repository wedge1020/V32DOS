/* ****************************************************************************
 *  free.c -- FREE: free space on the current device, as a loadable PROGRAM (C:\DOS\FREE.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    char num[24];
    int device = os->drive();
    int i, n;

    if (!os->drive_usable(device))
        return;
    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS) {
        n = 0;
        for (i = 0; i < DFS_ENTRIES; i++)
            if (dfs_dir[device][i].path[0] != '\0')
                n += dfs_dir[device][i].size;
        os->puts("    ");
        os->puts(dfs_devname(device));
        os->puts(" is read-only, ");
        os->putd(n);
        os->puts(" word(s) of files\n");
        return;
    }
    os->comma_num(os->free_units(device), num);
    os->puts("    ");
    os->puts(num);
    os->putc(' ');
    os->puts(dfs_unit(device));
    os->puts("s free on ");
    os->puts(dfs_devname(device));
    os->putc('\n');
    os->comma_num(os->total_units(device) - os->data_start(device), num);
    os->puts("    of ");
    os->puts(num);
    os->putc(' ');
    os->puts(dfs_unit(device));
    os->puts("s usable\n");
}
