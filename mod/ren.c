/* ****************************************************************************
 *  ren.c -- REN: rename files (wildcards allowed), as a loadable PROGRAM
 *  (C:\DOS\REN.COM). The built-in command in src/cmds.c does the same; this file
 *  is the command as a file, and an example of porting one. See docs/MODULES.md.
 *
 *    REN oldname newname            REN *.BAS *.BAK      REN GAME?.TXT PLAY?.TXT
 *  With wildcards the new name is a pattern over each old name; it stays in the same directory.
 * ****************************************************************************/

#include "dosmod.h"

/* One part (name or extension) of a new name: pattern `pat` over the old part `src`; `*` takes the
 * rest of the old part, `?` the character at its place, anything else stands for itself. */
static void ren_part(char *out, int *n, char *pat, int plen, char *src, int slen_)
{
    int k = 0, i;

    for (i = 0; i < plen && *n < DOS_MAX_PATH - 2; i++) {
        if (pat[i] == '*') {
            while (k < slen_ && *n < DOS_MAX_PATH - 2) {
                out[*n] = src[k];
                (*n)++;
                k++;
            }
            return;
        }
        if (pat[i] == '?') {
            if (k < slen_) {
                out[*n] = src[k];
                (*n)++;
            }
        } else {
            out[*n] = upch(pat[i]);
            (*n)++;
        }
        k++;
    }
}

/* the new name from the pattern and the old name (REN *.BAS *.BAK, REN OLD?.TXT NEW?.TXT) */
static void ren_merge(char *out, char *pat, char *old)
{
    int n = 0, od = -1, pd = -1, i, ol = slen(old), pl = slen(pat), el;
    char *es;

    for (i = 0; i < ol; i++)
        if (old[i] == '.')
            od = i;
    for (i = 0; i < pl; i++)
        if (pat[i] == '.')
            pd = i;
    ren_part(out, &n, pat, pd < 0 ? pl : pd, old, od < 0 ? ol : od);
    if (pd < 0) {                       /* no extension given: keep the old one */
        if (od >= 0) {
            out[n] = '.';
            n++;
            ren_part(out, &n, "*", 1, old + od + 1, ol - od - 1);
        }
    } else if (pl - pd - 1 > 0) {
        out[n] = '.';
        n++;
        es = old + ol;                  /* the old extension (none: an empty one) */
        el = 0;
        if (od >= 0) {
            es = old + od + 1;
            el = ol - od - 1;
        }
        ren_part(out, &n, pat + pd + 1, pl - pd - 1, es, el);
    }
    out[n] = '\0';
}

void main(void)
{
    char *t = os->args;
    char oldname[DOS_LINE_MAX];
    char newname[DOS_LINE_MAX];
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char name[DOS_MAX_PATH];
    char to[DOS_MAX_PATH];
    char from[DOS_MAX_PATH + 16];
    int i = 0, j = 0, wild, device, n;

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
        os->puts("Usage: REN oldname newname   (REN *.BAS *.BAK)\n");
        return;
    }
    wild = 0;
    for (i = 0; oldname[i] != '\0'; i++)
        if (oldname[i] == '*' || oldname[i] == '?')
            wild = 1;
    if (!wild) {
        if (os->rename(oldname, newname) < 0)
            os->print_error();
        return;
    }
    for (i = 0; newname[i] != '\0'; i++)
        if (newname[i] == '\\' || newname[i] == '/' || newname[i] == ':') {
            os->puts("With * or ? the new name is a pattern in the same directory (REN *.BAS *.BAK)\n");
            return;
        }
    os->split_wild(oldname, dirarg, comp);
    if (!os->parse_path(dirpath, &device, dirarg)) {
        os->print_error();
        return;
    }
    if (!os->drive_usable(device))
        return;
    n = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[device][i].path[0] == '\0' || dfs_dir[device][i].size < 0)
            continue;
        if (!os->path_list_child(dfs_dir[device][i].path, dirpath, name))
            continue;
        if (!os->wild_match(comp, name))
            continue;
        ren_merge(to, newname, name);
        scopy(from, dfs_devname(device));
        sappend(from, dfs_dir[device][i].path);
        os->puts(name);
        os->puts(" -> ");
        os->puts(to);
        os->putc('\n');
        if (os->rename(from, to) < 0) {
            os->print_error();
            break;
        }
        n++;
    }
    os->putd(n);
    os->puts(" file(s) renamed\n");
}
