/* ****************************************************************************
 *  tree.c -- TREE: show the directory structure of a drive or directory, as a PROGRAM (C:\DOS\TREE.COM).
 *
 *    TREE [drive:][path] [/F]
 *
 *  Draws the subdirectories in the style of MS-DOS TREE /A (plain ASCII, which every console font has):
 *
 *      +---NOTES
 *      |   \---OLD
 *      \---GAMES
 *
 *  /F also lists the files of each directory. Names come out in order, upper and lower case together.
 *  Exit status (IF ERRORLEVEL): 0 done, 1 the path is not a directory or a switch is wrong. Ctrl-C stops it.
 * ****************************************************************************/

#include "dosmod.h"

static int showfiles;                   /* /F */
static int stop;                        /* Ctrl-C was pressed */
static int pn;                          /* characters in prefix */
static char prefix[160];                /* the line art in front of the names of the directory being shown */

/* order of two names: < 0, 0, > 0 (case does not matter) */
static int namecmp(char *a, char *b)
{
    int i = 0, x, y;

    for (;;) {
        x = upch(a[i]);
        y = upch(b[i]);
        if (x != y || x == '\0')
            return x - y;
        i++;
    }
}

/* The child of directory `dir` (a canonical path, "" for the root) that comes first after `after` ("" asks for the
 * first one): a directory if want_dir, else a file. Its name into `out`; 0 when there is none. Names are unique in a
 * directory, so "after" is strict. */
static int next_child(int device, char *dir, int want_dir, char *after, char *out)
{
    char name[DOS_MAX_PATH];
    int i, found = 0;

    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[device][i].path[0] == '\0' || (dfs_dir[device][i].size < 0) != want_dir)
            continue;
        if (!os->path_list_child(dfs_dir[device][i].path, dir, name))
            continue;
        if (after[0] != '\0' && namecmp(name, after) <= 0)
            continue;
        if (!found || namecmp(name, out) < 0) {
            scopy(out, name);
            found = 1;
        }
    }
    return found;
}

/* the line art: prefix, then `art` (a branch), then the name */
static void line(char *art, char *name)
{
    os->puts(prefix);
    os->puts(art);
    os->puts(name);
    os->putc('\n');
}

/* show directory `dir` of `device`: its files (with /F), then each subdirectory with what is in it */
static void walk(int device, char *dir)
{
    char cur[DOS_MAX_PATH];
    char nxt[DOS_MAX_PATH];
    char sub[DOS_MAX_PATH];
    int subdirs, last, files = 0, keep;

    cur[0] = '\0';
    subdirs = next_child(device, dir, 1, cur, nxt);
    if (showfiles) {
        while (next_child(device, dir, 0, cur, nxt) && !stop) {
            scopy(cur, nxt);
            line(subdirs ? "|   " : "    ", cur);
            files++;
            if (os->breakhit())
                stop = 1;
        }
        if (files > 0 && !stop) {                   /* a line of space under the files, as MS-DOS does */
            os->puts(prefix);
            os->puts(subdirs ? "|" : "");
            os->putc('\n');
        }
    }
    cur[0] = '\0';
    keep = pn;
    while (!stop && next_child(device, dir, 1, cur, nxt)) {
        scopy(cur, nxt);
        last = !next_child(device, dir, 1, cur, nxt);
        line(last ? "\\---" : "+---", cur);
        if (os->breakhit()) {
            stop = 1;
            break;
        }
        if (pn + 4 < 150) {                        /* deeper than that is not drawn indented any more */
            scopy(prefix + pn, last ? "    " : "|   ");
            pn += 4;
        }
        scopy(sub, dir);
        sappend(sub, "\\");
        sappend(sub, cur);
        walk(device, sub);
        pn = keep;
        prefix[pn] = '\0';
    }
}

void main(void)
{
    char arg[DOS_LINE_MAX];
    char path[DOS_MAX_PATH];
    char shown[DOS_LINE_MAX];
    char dummy[DOS_MAX_PATH];
    char none[2];
    char *a = os->args;
    int i = 0, n, device, idx, have = 0;

    showfiles = 0;
    stop = 0;
    pn = 0;
    prefix[0] = '\0';
    arg[0] = '\0';
    for (;;) {
        while (a[i] == ' ' || a[i] == '\t')
            i++;
        if (a[i] == '\0')
            break;
        if (a[i] == '/') {
            if (upch(a[i + 1]) == 'F' && (a[i + 2] == '\0' || a[i + 2] == ' ' || a[i + 2] == '\t')) {
                showfiles = 1;
                i += 2;
                continue;
            }
            if (a[i + 1] == '?') {
                os->puts("Show the directory structure of a drive or directory.\n\n"
                         "TREE [drive:][path] [/F]\n\n"
                         "  /F  Also show the files in each directory\n");
                return;
            }
            os->puts("Invalid switch\n");
            os->set_errorlevel(1);
            return;
        }
        if (have) {
            os->puts("Too many parameters\n");
            os->set_errorlevel(1);
            return;
        }
        have = 1;
        n = 0;
        while (a[i] != '\0' && a[i] != ' ' && a[i] != '\t') {
            if (n < DOS_LINE_MAX - 1) {
                arg[n] = a[i];
                n++;
            }
            i++;
        }
        arg[n] = '\0';
    }
    if (!os->parse_path(path, &device, arg)) {
        os->print_error();
        return;
    }
    if (!os->drive_usable(device)) {
        os->set_errorlevel(1);
        return;
    }
    if (path[0] != '\0') {
        idx = os->find(device, path);
        if (idx < 0 || dfs_dir[device][idx].size >= 0) {
            os->puts("Invalid path\n");
            os->set_errorlevel(1);
            return;
        }
    }
    scopy(shown, dfs_devname(device));
    sappend(shown, path[0] == '\0' ? "\\" : path);
    os->puts("Folder tree of ");
    os->puts(shown);
    os->putc('\n');
    walk(device, path);
    none[0] = '\0';
    if (!stop && !next_child(device, path, 1, none, dummy)) {
        if (!showfiles || !next_child(device, path, 0, none, dummy))
            os->putc('\n');                         /* (the files of /F leave a blank line already) */
        os->puts("No subfolders exist\n");
    }
}
