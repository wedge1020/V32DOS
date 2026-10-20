/* ****************************************************************************
 *  dir.c -- DIR: list a directory, as a loadable PROGRAM (C:\DOS\DIR.COM).
 *  The built-in command in src/cmds.c does the same; see docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

/* one line of the listing: name padded to 20, then the size or <DIR> */
static void show_file(int device, char *name, int size)
{
    char disp[24];
    char num[24];
    char num9[12];

    os->ljust(disp, name, 20);
    os->comma_num(size, num);
    os->rjust(num9, num, 9);
    os->puts(disp);
    os->puts(num9);
    os->putc(' ');
    os->puts(dfs_unit(device));
    os->puts("s\n");
}

static void show_dir(char *name)
{
    char disp[24];

    os->ljust(disp, name, 20);
    os->puts(disp);
    os->puts("<DIR>\n");
}

void main(void)
{
    char *tail = os->args;
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char listpath[DOS_MAX_PATH];
    char full[DOS_MAX_PATH];
    char shown[DOS_LINE_MAX];
    char name[DOS_MAX_PATH];
    char num[24];
    int device, i, n, haswild, usepat, single, files, dirs, words, listed;

    /* what to list: split off a wildcarded last component, if any */
    haswild = 0;
    dirarg[0] = '\0';
    comp[0] = '\0';
    if (tail[0] != '\0') {
        os->split_wild(tail, dirarg, comp);
        for (i = 0; comp[i] != '\0'; i++)
            if (comp[i] == '*' || comp[i] == '?')
                haswild = 1;
    }
    if (!os->parse_path(dirpath, &device, dirarg)) {
        os->print_error();
        return;
    }
    if (!os->drive_usable(device))
        return;

    single = -1;             /* entry to show alone, -1: list a directory */
    usepat = 0;              /* filter the listing through comp */
    scopy(listpath, dirpath);
    if (!haswild && comp[0] == '\0') {
        /* a directory was named (or nothing: the working directory) */
        if (dirpath[0] != '\0') {
            i = os->find(device, dirpath);
            if (i < 0) {
                os->puts("File not found\n");
                return;
            }
            if (dfs_dir[device][i].size >= 0)
                single = i;              /* it is a file: show it alone */
        }
    } else if (!haswild) {
        /* a name without wildcards: a file, or a directory to list */
        n = slen(dirpath);
        if (n == 0) {
            if (slen(comp) + 1 >= DOS_MAX_PATH) {
                os->puts("Invalid path\n");
                return;
            }
            full[0] = '\\';            /* paths are kept as \A\B */
            scopy(full + 1, comp);
        } else {
            if (n + 1 + slen(comp) >= DOS_MAX_PATH) {
                os->puts("Invalid path\n");
                return;
            }
            scopy(full, dirpath);
            full[n] = '\\';
            scopy(full + n + 1, comp);
        }
        i = os->find(device, full);
        if (i < 0) {
            os->puts("File not found\n");
            return;
        }
        if (dfs_dir[device][i].size >= 0)
            single = i;
        else
            scopy(listpath, full);
    } else {
        /* wildcards: list dirpath's children that match comp */
        if (dirpath[0] != '\0') {
            i = os->find(device, dirpath);
            if (i < 0 || dfs_dir[device][i].size >= 0) {
                os->puts("Directory not found\n");
                return;
            }
        }
        usepat = 1;
    }

    os->puts("\n Volume in ");
    os->puts(dfs_devname(device));
    os->puts(" is ");
    os->puts(os->volume(device));
    os->putc('\n');
    if (single >= 0) {
        /* the header names the directory the file lives in */
        scopy(listpath, dfs_dir[device][single].path);
        n = slen(listpath);
        while (n > 0 && listpath[n - 1] != '\\')
            n--;
        if (n > 0)
            listpath[n - 1] = '\0';
        else
            listpath[0] = '\0';
    }
    scopy(shown, dfs_devname(device));
    if (listpath[0] == '\0')
        sappend(shown, "\\");
    else
        sappend(shown, listpath);
    os->puts(" Directory of ");
    os->puts(shown);
    os->puts("\n\n");

    files = 0;
    dirs = 0;
    words = 0;
    listed = 0;
    if (single >= 0) {
        os->path_last(dfs_dir[device][single].path, name);
        show_file(device, name, dfs_dir[device][single].size);
        files = 1;
        words = dfs_dir[device][single].size;
    } else {
        if (!usepat) {
            show_dir(".");
            show_dir("..");
            dirs = 2;
        }
        for (i = 0; i < DFS_ENTRIES; i++) {
            if (dfs_dir[device][i].path[0] == '\0')
                continue;
            if (!os->path_list_child(dfs_dir[device][i].path, listpath, name))
                continue;
            if (usepat && !os->wild_match(comp, name))
                continue;
            listed++;
            if (dfs_dir[device][i].size < 0) {
                show_dir(name);
                dirs++;
            } else {
                show_file(device, name, dfs_dir[device][i].size);
                files++;
                words += dfs_dir[device][i].size;
            }
        }
        if (usepat && listed == 0) {
            os->puts("File not found\n");
            return;
        }
    }

    os->puts("\n     ");
    os->putd(files);
    os->puts(" file(s)");
    os->comma_num(words, num);
    os->putc(' ');
    os->puts(num);
    os->putc(' ');
    os->puts(dfs_unit(device));
    os->puts("s\n     ");
    os->putd(dirs);
    os->puts(" dir(s)\n");
    os->comma_num(os->free_units(device), num);
    os->puts("     ");
    os->puts(num);
    os->putc(' ');
    os->puts(dfs_unit(device));
    os->puts("s free\n");
}
