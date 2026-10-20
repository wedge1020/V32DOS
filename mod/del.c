/* ****************************************************************************
 *  del.c -- DEL: delete files (wildcards allowed), as a loadable PROGRAM (C:\DOS\DEL.COM).
 *  The built-in command in src/cmds.c does the same; see docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    char *name = os->args;
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char dname[DOS_MAX_PATH];
    int device, i, wild, n;

    if (name[0] == '\0') {
        os->puts("File name required:  DEL filename\n");
        return;
    }
    wild = 0;
    for (i = 0; name[i] != '\0'; i++)
        if (name[i] == '*' || name[i] == '?')
            wild = 1;
    if (!wild) {
        if (os->delete(name) < 0)
            os->print_error();
        return;
    }
    os->split_wild(name, dirarg, comp);
    if (!os->parse_path(dirpath, &device, dirarg)) {
        os->print_error();
        return;
    }
    if (!os->drive_usable(device))
        return;
    if (!os->writable(device)) {
        os->print_error();
        return;
    }
    n = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[device][i].path[0] == '\0')
            continue;
        if (dfs_dir[device][i].size < 0)
            continue;                       /* directories survive DEL */
        if (!os->path_list_child(dfs_dir[device][i].path, dirpath, dname))
            continue;
        if (!os->wild_match(comp, dname))
            continue;
        dfs_dir[device][i].path[0] = '\0';
        n++;
    }
    if (n > 0)
        os->write_dir(device);
    os->putd(n);
    os->puts(" file(s) deleted\n");
}
