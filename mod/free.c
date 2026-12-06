/* ****************************************************************************
 *  free.c -- FREE [drive:]: free space on the current device (or the drive named), as a loadable PROGRAM (C:\DOS\FREE.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    char num[24];
    char path[DOS_MAX_PATH];
    char *t = os->args;
    int device = os->drive();
    int i, n, files = 0, bytes = 0, total, free_;

    while (*t == ' ')
        t++;
    if (*t != '\0' && !os->parse_path(path, &device, t)) {         /* FREE [drive:] */
        os->print_error();
        return;
    }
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

    /* what the files take, and why free + files may not add up to usable: a compressed volume's
     * usable space is at the ratio it was made for, its free space at the ratio its files get */
    for (i = 0; i < DFS_ENTRIES; i++)
        if (dfs_dir[device][i].path[0] != '\0' && dfs_dir[device][i].size >= 0) {
            files++;
            bytes += dfs_dir[device][i].size;
        }
    total = os->total_units(device) - os->data_start(device);
    free_ = os->free_units(device);
    os->comma_num(bytes, num);
    os->puts("    ");
    os->puts(num);
    os->putc(' ');
    os->puts(dfs_unit(device));
    os->puts("s in ");
    os->putd(files);
    os->puts(" file(s)\n");
    n = total - free_ - bytes;
    if (n < 0)
        n = -n;
    if (n > total / 20 + 64)
        os->puts("    (compressed: free is estimated at the ratio the files get so far)\n");
}
