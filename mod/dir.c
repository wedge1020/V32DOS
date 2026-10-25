/* ****************************************************************************
 *  dir.c -- DIR: list a directory, as a loadable PROGRAM (C:\DOS\DIR.COM).
 *  The built-in command in src/cmds.c does the same; see docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

static int wide;                /* DIR /W: names only, five to a line */
static int wcol;                /* cells used on the current line of a wide listing */

/* one entry of a wide listing: a cell is 16 characters, and a long name takes
 * as many cells as it needs */
static void wide_cell(char *text)
{
    char cell[96];
    int n = slen(text);
    int cells = (n + 16) / 16;      /* leaves at least one space */

    if (wcol > 0 && wcol + cells > 5) {
        os->putc('\n');
        wcol = 0;
    }
    os->ljust(cell, text, cells * 16);
    os->puts(cell);
    wcol += cells;
}

static void wide_end(void)
{
    if (wcol > 0)
        os->putc('\n');
    wcol = 0;
}

/* one line of the listing: name padded to 20, then the size or <DIR> */
static void show_file(int device, char *name, int size)
{
    char disp[24];
    char num[24];
    char num9[12];

    if (wide) {
        wide_cell(name);
        return;
    }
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
    char br[80];

    if (wide) {
        br[0] = '[';
        scopy(br + 1, name);
        sappend(br, "]");
        wide_cell(br);
        return;
    }
    os->ljust(disp, name, 20);
    os->puts(disp);
    os->puts("<DIR>\n");
}

/* Take the switches out of the command tail: /W. Returns 0 (after saying so)
 * for one it does not know. */
static int switches(char *from, char *to)
{
    int i = 0, j = 0, c;

    while (from[i] != '\0') {
        if (from[i] == '/') {
            c = upch(from[i + 1]);
            if (c != 'W' || (from[i + 2] != '\0' && from[i + 2] != ' ' && from[i + 2] != '/')) {
                os->puts("Invalid switch\n");
                return 0;
            }
            wide = 1;
            i += 2;
            continue;
        }
        if (j < DOS_LINE_MAX - 1)
            to[j++] = from[i];
        i++;
    }
    to[j] = '\0';
    return 1;
}

static int dir_order[DFS_ENTRIES];      /* the entries to list, sorted */

/* does entry a come before entry b: directories first, then by name */
static int dir_before(int device, int a, int b)
{
    char na[DOS_MAX_PATH];
    char nb[DOS_MAX_PATH];
    int da = dfs_dir[device][a].size < 0, db = dfs_dir[device][b].size < 0, i = 0;

    if (da != db)
        return da;
    os->path_last(dfs_dir[device][a].path, na);
    os->path_last(dfs_dir[device][b].path, nb);
    while (na[i] != '\0' && na[i] == nb[i])
        i++;
    return na[i] < nb[i];
}

void main(void)
{
    char *tail;
    char targ[DOS_LINE_MAX];
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char listpath[DOS_MAX_PATH];
    char full[DOS_MAX_PATH];
    char shown[DOS_LINE_MAX];
    char name[DOS_MAX_PATH];
    char num[24];
    int device, i, n, haswild, usepat, single, files, dirs, words, listed;

    wide = 0;
    wcol = 0;
    if (!switches(os->args, targ))
        return;
    tail = targ;
    while (tail[0] == ' ')
        tail++;
    /* trailing blanks left by a removed switch */
    for (i = slen(tail); i > 0 && tail[i - 1] == ' '; i--)
        tail[i - 1] = '\0';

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
                os->set_errorlevel(1);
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
            os->set_errorlevel(1);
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
                os->set_errorlevel(1);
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
        /* the matches, directories first and each group in name order */
        for (i = 0; i < DFS_ENTRIES; i++) {
            if (dfs_dir[device][i].path[0] == '\0')
                continue;
            if (!os->path_list_child(dfs_dir[device][i].path, listpath, name))
                continue;
            if (usepat && !os->wild_match(comp, name))
                continue;
            for (n = listed; n > 0 && dir_before(device, i, dir_order[n - 1]); n--)
                dir_order[n] = dir_order[n - 1];
            dir_order[n] = i;
            listed++;
        }
        for (n = 0; n < listed; n++) {
            i = dir_order[n];
            os->path_list_child(dfs_dir[device][i].path, listpath, name);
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
            os->set_errorlevel(1);
            return;
        }
    }

    wide_end();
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
