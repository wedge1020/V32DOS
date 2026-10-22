/* ****************************************************************************
 *  move.c -- MOVE: move files or rename them, as a loadable PROGRAM
 *  (C:\DOS\MOVE.COM).
 *
 *    MOVE source destination      source: a file, a directory, or a pattern (*.BAS)
 *                                 destination: a new name, or a directory / device
 *                                 (MOVE GORILLA.BAS ..   MOVE *.BAS MEM2:)
 *
 *  Within a device the entry is just renamed; to another device the file is
 *  copied and the original deleted once the copy is complete.
 * ****************************************************************************/

#include "dosmod.h"

/* copy one file; 1 when it worked (a partial copy is removed) */
static int copy_file(char *src, char *dst)
{
    int h1, h2, c, fail = 0;

    h1 = os->fopen(src, 0);
    if (h1 < 0)
        return 0;
    h2 = os->fopen(dst, 1);
    if (h2 < 0) {
        os->fclose(h1);
        return 0;
    }
    for (;;) {
        c = os->fgetc(h1);
        if (c < 0)
            break;
        if (os->fputc(h2, c) < 0) {
            fail = 1;
            break;
        }
    }
    os->fclose(h1);
    if (os->fclose(h2) < 0)
        fail = 1;
    if (fail) {
        os->delete(dst);
        return 0;
    }
    return 1;
}

static void join(char *out, int device, char *dir, char *name)
{
    scopy(out, dfs_devname(device));
    sappend(out, "\\");
    if (dir[0] != '\0') {
        sappend(out, dir);
        sappend(out, "\\");
    }
    sappend(out, name);
}

/* move one file or directory; 1 on success (the error is set otherwise) */
static int move_one(int d1, char *from, int d2, char *to, int is_dir)
{
    if (d1 == d2)
        return os->rename(from, to) >= 0;
    if (is_dir) {
        os->puts("A directory cannot be moved to another device.\n");
        return 0;
    }
    if (!copy_file(from, to))
        return 0;
    return os->delete(from) >= 0;
}

void main(void)
{
    char src[DOS_LINE_MAX];
    char dst[DOS_LINE_MAX + 80];
    char name[DOS_MAX_PATH];
    char p1[DOS_MAX_PATH];
    char p2[DOS_MAX_PATH];
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char from[DOS_LINE_MAX + 80];
    int d1, d2, i = 0, j = 0, wild, isdir, files;
    char *t = os->args;

    while (t[i] != '\0' && t[i] != ' ' && t[i] != '\t') {
        if (j < DOS_LINE_MAX - 1) {
            src[j] = t[i];
            j++;
        }
        i++;
    }
    src[j] = '\0';
    while (t[i] == ' ' || t[i] == '\t')
        i++;
    j = 0;
    while (t[i] != '\0') {
        if (j < DOS_LINE_MAX - 1) {
            dst[j] = t[i];
            j++;
        }
        i++;
    }
    dst[j] = '\0';
    if (src[0] == '\0' || dst[0] == '\0') {
        os->puts("Usage: MOVE source destination   (source may have * and ?)\n");
        return;
    }
    wild = 0;
    for (i = 0; src[i] != '\0'; i++)
        if (src[i] == '*' || src[i] == '?')
            wild = 1;
    if (!os->parse_path(p2, &d2, dst)) {
        os->print_error();
        return;
    }
    i = p2[0] == '\0' ? 0 : os->find(d2, p2);
    j = p2[0] == '\0' || (i >= 0 && dfs_dir[d2][i].size < 0);   /* a directory or a device root */

    if (!wild) {
        if (!os->parse_path(p1, &d1, src)) {
            os->print_error();
            return;
        }
        i = os->find(d1, p1);
        if (i < 0) {
            os->puts("File not found\n");
            return;
        }
        isdir = dfs_dir[d1][i].size < 0;
        if (j) {                            /* into the directory, under the same name */
            os->path_last(p1, name);
            join(dst, d2, p2, name);
            if (!os->parse_path(p2, &d2, dst)) {
                os->print_error();
                return;
            }
        }
        if (d1 == d2 && streq(p1, p2)) {
            os->puts("Source and destination are the same\n");
            return;
        }
        join(from, d1, "", p1);             /* the full path of the source */
        if (!move_one(d1, from, d2, dst, isdir))
            os->print_error();
        return;
    }

    if (!j) {
        os->puts("With * or ? the destination must be a directory or a device: MOVE *.BAS MEM2:\n");
        return;
    }
    os->split_wild(src, dirarg, comp);
    if (!os->parse_path(p1, &d1, dirarg)) {
        os->print_error();
        return;
    }
    if (!os->drive_usable(d1))
        return;
    files = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[d1][i].path[0] == '\0' || dfs_dir[d1][i].size < 0)
            continue;
        if (!os->path_list_child(dfs_dir[d1][i].path, p1, name))
            continue;
        if (!os->wild_match(comp, name))
            continue;
        if (d1 == d2 && streq(p1, p2))
            continue;
        join(from, d1, p1, name);
        join(dst, d2, p2, name);
        os->puts(name);
        os->putc('\n');
        if (!move_one(d1, from, d2, dst, 0)) {
            os->print_error();
            break;
        }
        files++;
    }
    os->putd(files);
    os->puts(" file(s) moved\n");
}
