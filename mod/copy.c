/* ****************************************************************************
 *  copy.c -- COPY: copy files (wildcards allowed), as a loadable PROGRAM
 *  (C:\DOS\COPY.COM). The built-in command in src/cmds.c does the same; see
 *  docs/MODULES.md.
 *
 *    COPY source destination      source: a file, or a pattern: *.BAS  A?.TXT  *.*
 *                                 destination: a file name, or a directory / device
 *                                 (a pattern needs a directory: COPY *.BAS R:)
 * ****************************************************************************/

#include "dosmod.h"

/* copy one file; the bytes copied, or -1 (the error is set; a partial copy is removed) */
static int copy_file(char *src, char *dst)
{
    int h1, h2, c, n = 0, fail = 0;

    h1 = os->fopen(src, 0);
    if (h1 < 0)
        return -1;
    h2 = os->fopen(dst, 1);
    if (h2 < 0) {
        os->fclose(h1);
        return -1;
    }
    for (;;) {
        c = os->fgetc(h1);
        if (c < 0)
            break;
        if (os->fputc(h2, c) < 0) {
            fail = 1;
            break;
        }
        n++;
    }
    os->fclose(h1);
    if (os->fclose(h2) < 0)
        fail = 1;
    if (fail) {
        os->delete(dst);
        return -1;
    }
    return n;
}

/* the path "DEV:\dir\name" of `name` in directory `dir` (a parsed path, may be empty) of `device` */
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
    int d1, d2, n, i = 0, j = 0, wild, files;
    char *t = os->args;

    /* the two arguments: the first word, then the rest of the line */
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
        os->puts("Usage: COPY source destination   (source may have * and ?)\n");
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
    /* is the destination a directory (or a device's root)? */
    i = p2[0] == '\0' ? 0 : os->find(d2, p2);
    j = p2[0] == '\0' || (i >= 0 && dfs_dir[d2][i].size < 0);

    if (!wild) {
        if (!os->parse_path(p1, &d1, src)) {
            os->print_error();
            return;
        }
        if (j) {                            /* into it, under the source's own name */
            os->path_last(p1, name);
            join(dst, d2, p2, name);
            if (!os->parse_path(p2, &d2, dst)) {
                os->print_error();
                return;
            }
        }
        if (d1 == d2 && streq(p1, p2)) {
            os->puts("File cannot be copied onto itself\n");
            return;
        }
        n = copy_file(src, dst);
        if (n < 0) {
            os->print_error();
            return;
        }
        os->puts("    ");
        os->putd(n);
        os->puts(" byte(s) copied\n");
        return;
    }

    /* a pattern: every file of the directory that matches, into the destination directory */
    if (!j) {
        os->puts("With * or ? the destination must be a directory or a device: COPY *.BAS R:\n");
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
            continue;                       /* a file onto itself */
        join(from, d1, p1, name);
        join(dst, d2, p2, name);
        os->puts(name);
        os->putc('\n');
        n = copy_file(from, dst);
        if (n < 0) {
            os->print_error();
            break;
        }
        files++;
    }
    os->putd(files);
    os->puts(" file(s) copied\n");
}
