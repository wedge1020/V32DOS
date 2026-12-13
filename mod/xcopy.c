/* ****************************************************************************
 *  xcopy.c -- XCOPY: copy files and whole directory trees, as a PROGRAM (C:\DOS\XCOPY.COM).
 *
 *    XCOPY source [destination] [/S] [/E] [/Y]
 *
 *  source: a file, a pattern (*.BAS, A?.TXT) or a directory (all its files). destination: a directory (it is made as
 *  the files need it; by default the current one) or, for one file, a file name. Without /S only the files of the
 *  source directory are copied. /S goes down into the subdirectories too (it makes the directories the files need),
 *  /E also makes the subdirectories that hold nothing. Without /Y a file that is already there is asked about:
 *  Yes, No, or All (for the rest).
 *
 *  The copy goes character by character through the file system, as COPY does, so it works between word- and
 *  byte-addressed volumes and compressed ones alike. Each file is listed as it is copied.
 *
 *  Exit status (IF ERRORLEVEL): 0 copied, 1 no file found, 4 the line or a path is wrong, 5 a file could not be
 *  written (the disk is full): the copy stops there.
 * ****************************************************************************/

#include "dosmod.h"

static int sdev, ddev;                  /* the source's and the destination's device */
static char spath[DOS_MAX_PATH];        /* the source directory being copied ("" is the root), grows and shrinks with the descent */
static char dpath[DOS_MAX_PATH];        /* ...and the destination directory it goes to */
static char comp[DOS_LINE_MAX];         /* the pattern the files must match */
static int subdirs, empties, yes;       /* /S, /E, /Y (and "All" answered) */
static int copied, failed, stop;

/* the full name "DEV:\dir\name" for fopen */
static void full(char *out, int device, char *dir, char *name)
{
    scopy(out, dfs_devname(device));
    sappend(out, "\\");
    if (dir[0] != '\0') {
        sappend(out, dir + 1);
        sappend(out, "\\");
    }
    sappend(out, name);
}

/* is directory b the same as directory a, or inside it (canonical paths) */
static int inside(char *a, char *b)
{
    int n = slen(a), i;

    for (i = 0; i < n; i++)
        if (upch(a[i]) != upch(b[i]))
            return 0;
    return b[n] == '\0' || b[n] == '\\';
}

/* copy one file; the characters copied, or -1 (the error is set; a partial copy is removed) */
static int copy_file(char *src, char *dst)
{
    int h1, h2, c, n = 0, bad = 0;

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
            bad = 1;
            break;
        }
        n++;
    }
    os->fclose(h1);
    if (os->fclose(h2) < 0)
        bad = 1;
    if (bad) {
        os->delete(dst);
        return -1;
    }
    return n;
}

/* Copy what matches in spath into dpath, and below it (with /S). */
static void copy_dir(void)
{
    char name[DOS_MAX_PATH];
    char from[DOS_LINE_MAX];
    char to[DOS_LINE_MAX];
    char answer[DOS_LINE_MAX];
    int i, a, b, got, c;

    /* the files first */
    for (i = 0; i < DFS_ENTRIES && !stop; i++) {
        if (dfs_dir[sdev][i].path[0] == '\0' || dfs_dir[sdev][i].size < 0)
            continue;
        if (!os->path_list_child(dfs_dir[sdev][i].path, spath, name))
            continue;
        if (!os->wild_match(comp, name))
            continue;
        full(from, sdev, spath, name);
        full(to, ddev, dpath, name);
        if (slen(dpath) + slen(name) + 2 >= DOS_MAX_PATH) {
            os->puts("Path too long: ");
            os->puts(to);
            os->putc('\n');
            failed = 1;
            continue;
        }
        if (!yes && os->exists(to)) {
            os->puts("Overwrite ");
            os->puts(to);
            os->puts(" (Yes/No/All)? ");
            os->flush();
            if (os->getline(answer, DOS_LINE_MAX) < 0)
                answer[0] = 'N';
            c = upch(answer[0]);
            if (c == 'A')
                yes = 1;
            else if (c != 'Y')
                continue;
        }
        os->puts(from);
        os->putc('\n');
        got = copy_file(from, to);
        if (got < 0) {
            os->print_error();
            failed = 1;
            stop = 1;
            break;
        }
        copied++;
        if (os->breakhit())
            stop = 1;
    }
    if (!subdirs)
        return;
    /* ...then each subdirectory (the entries are looked at by number: the copy adds entries, but only to the destination) */
    for (i = 0; i < DFS_ENTRIES && !stop; i++) {
        if (dfs_dir[sdev][i].path[0] == '\0' || dfs_dir[sdev][i].size >= 0)
            continue;
        if (!os->path_list_child(dfs_dir[sdev][i].path, spath, name))
            continue;
        a = slen(spath);
        b = slen(dpath);
        if (b + slen(name) + 2 >= DOS_MAX_PATH) {
            os->puts("Path too long: ");
            os->puts(dpath);
            os->putc('\\');
            os->puts(name);
            os->putc('\n');
            failed = 1;
            continue;
        }
        sappend(spath, "\\");
        sappend(spath, name);
        sappend(dpath, "\\");
        sappend(dpath, name);
        if (empties) {
            full(to, ddev, dpath, "");
            to[slen(to) - 1] = '\0';                /* "DEV:\dir\name" without the empty name: drop the last backslash */
            if (os->find(ddev, dpath) < 0 && os->mkdir(to) < 0) {
                os->print_error();
                failed = 1;
                stop = 1;
            }
        }
        if (!stop)
            copy_dir();
        spath[a] = '\0';
        dpath[b] = '\0';
    }
}

static void usage(void)
{
    os->puts("Copies files and directory trees.\n\n"
             "XCOPY source [destination] [/S] [/E] [/Y]\n\n"
             "  source       a file, a pattern (*.BAS) or a directory\n"
             "  destination  a directory (made if needed) or, for one file, a name\n"
             "  /S           also copy the subdirectories that hold files\n"
             "  /E           also copy empty subdirectories (implies /S)\n"
             "  /Y           do not ask before overwriting a file\n");
}

void main(void)
{
    char src[DOS_LINE_MAX];
    char dst[DOS_LINE_MAX];
    char word[DOS_LINE_MAX];
    char dirarg[DOS_LINE_MAX];
    char from[DOS_LINE_MAX];
    char to[DOS_LINE_MAX];
    char *a = os->args;
    int i = 0, n, c, names = 0, wild, idx, srcfile, dstisdir, got;

    subdirs = 0;
    empties = 0;
    yes = 0;
    copied = 0;
    failed = 0;
    stop = 0;
    src[0] = '\0';
    dst[0] = '\0';
    for (;;) {
        while (a[i] == ' ' || a[i] == '\t')
            i++;
        if (a[i] == '\0')
            break;
        if (a[i] == '/') {
            c = upch(a[i + 1]);
            if (c == '?') {
                usage();
                return;
            }
            if ((c != 'S' && c != 'E' && c != 'Y') ||
                (a[i + 2] != '\0' && a[i + 2] != ' ' && a[i + 2] != '\t')) {
                os->puts("Invalid switch\n");
                os->set_errorlevel(4);
                return;
            }
            if (c == 'S')
                subdirs = 1;
            else if (c == 'E')
                empties = 1;
            else
                yes = 1;
            i += 2;
            continue;
        }
        n = 0;
        while (a[i] != '\0' && a[i] != ' ' && a[i] != '\t') {
            if (n < DOS_LINE_MAX - 1) {
                word[n] = a[i];
                n++;
            }
            i++;
        }
        word[n] = '\0';
        if (names == 0)
            scopy(src, word);
        else if (names == 1)
            scopy(dst, word);
        names++;
    }
    if (names < 1 || names > 2) {
        os->puts(names < 1 ? "Usage: XCOPY source [destination] [/S] [/E] [/Y]\n" : "Invalid number of parameters\n");
        os->set_errorlevel(4);
        return;
    }
    if (empties)
        subdirs = 1;

    /* the source: a directory (all its files), a file, or a pattern */
    wild = 0;
    for (i = 0; src[i] != '\0'; i++)
        if (src[i] == '*' || src[i] == '?')
            wild = 1;
    srcfile = 0;
    if (wild) {
        os->split_wild(src, dirarg, comp);
        if (!os->parse_path(spath, &sdev, dirarg)) {
            os->print_error();
            os->set_errorlevel(4);
            return;
        }
    } else {
        if (!os->parse_path(spath, &sdev, src)) {
            os->print_error();
            os->set_errorlevel(4);
            return;
        }
        idx = spath[0] == '\0' ? -1 : os->find(sdev, spath);
        if (spath[0] != '\0' && idx < 0) {
            os->puts("File not found - ");
            os->puts(src);
            os->putc('\n');
            os->set_errorlevel(4);
            return;
        }
        if (idx >= 0 && dfs_dir[sdev][idx].size >= 0) {         /* one file: its directory, and its name as the pattern */
            srcfile = 1;
            os->path_last(spath, comp);
            n = slen(spath) - slen(comp) - 1;
            if (n < 0)
                n = 0;
            spath[n] = '\0';
        } else {
            scopy(comp, "*");
        }
    }
    if (!os->drive_usable(sdev)) {
        os->set_errorlevel(4);
        return;
    }
    if (spath[0] != '\0') {
        idx = os->find(sdev, spath);
        if (idx < 0 || dfs_dir[sdev][idx].size >= 0) {
            os->puts("Path not found - ");
            os->puts(src);
            os->putc('\n');
            os->set_errorlevel(4);
            return;
        }
    }

    /* the destination */
    if (!os->parse_path(dpath, &ddev, dst)) {
        os->print_error();
        os->set_errorlevel(4);
        return;
    }
    if (!os->drive_usable(ddev)) {
        os->set_errorlevel(4);
        return;
    }
    if (!os->writable(ddev)) {
        os->print_error();
        os->set_errorlevel(4);
        return;
    }
    idx = dpath[0] == '\0' ? -1 : os->find(ddev, dpath);
    dstisdir = dpath[0] == '\0' || (idx >= 0 && dfs_dir[ddev][idx].size < 0);
    n = slen(dst);
    if (dst[0] == '\0' || dst[n - 1] == '\\' || dst[n - 1] == '/' || dst[n - 1] == ':')
        dstisdir = 1;
    if (!srcfile || subdirs)                                    /* more than one file can come: it is a directory */
        dstisdir = 1;
    if (dstisdir && idx >= 0 && dfs_dir[ddev][idx].size >= 0) {
        os->puts("Invalid destination - ");
        os->puts(dst);
        os->putc('\n');
        os->set_errorlevel(4);
        return;
    }
    if (sdev == ddev && subdirs && inside(spath, dpath)) {
        os->puts("Cannot perform a cyclic copy\n");
        os->set_errorlevel(4);
        return;
    }
    if (sdev == ddev && dstisdir && streq(spath, dpath)) {
        os->puts("File cannot be copied onto itself\n");
        os->set_errorlevel(4);
        return;
    }

    if (!dstisdir) {                                            /* XCOPY FILE NEWNAME */
        full(from, sdev, spath, comp);
        if (!yes && idx >= 0) {
            os->puts("Overwrite ");
            os->puts(dst);
            os->puts(" (Yes/No/All)? ");
            os->flush();
            if (os->getline(word, DOS_LINE_MAX) < 0 || (upch(word[0]) != 'Y' && upch(word[0]) != 'A')) {
                os->puts("0 File(s) copied\n");
                os->set_errorlevel(1);
                return;
            }
        }
        scopy(to, spath);
        sappend(to, "\\");
        sappend(to, comp);
        if (sdev == ddev && streq(to, dpath)) {
            os->puts("File cannot be copied onto itself\n");
            os->set_errorlevel(4);
            return;
        }
        os->puts(from);
        os->putc('\n');
        got = copy_file(from, dst);
        if (got < 0) {
            os->print_error();
            os->set_errorlevel(5);
            return;
        }
        os->puts("1 File(s) copied\n");
        return;
    }
    copy_dir();
    os->putd(copied);
    os->puts(" File(s) copied\n");
    if (failed)
        os->set_errorlevel(5);
    else if (copied == 0)
        os->set_errorlevel(1);
}
