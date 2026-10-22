/* ****************************************************************************
 *  v32dos-cmds.c -- the V32DOS commands (V32DOS 1.1), included by v32dos.c.
 *
 *  Everything the user can type except EDIT (in v32dos-edit.c) and
 *  BASIC (in v32dos-basic.c): DIR CD MD
 *  RD TYPE COPY DEL REN FREE FORMAT FDISK CLS DATE TIME ECHO KBD VER HELP
 *  (BYTEADDR is in v32dos-byteaddr.c). The shell (shell.c) runs them as
 *  files, C:\\DOS\\*.COM, whose stubs name these functions (cmdtab.c),
 *  working on the devices MEM: (memory card), R: (RAM disk) and C: (the
 *  read-only install disk in the cartridge) through the file layer of
 *  v32dos-fs.c. BIOS: is recognized but not mounted.
 *
 *  Needs: the configuration defines, the string helpers (upch scopy
 *  sappend streq slen comma_num ljust rjust wild_match), the keyboard
 *  (v32dos_getkey) and the file system of v32dos-fs.c.
 * ****************************************************************************/

static int dos_errorlevel = 0;          /* the last command's exit status: IF ERRORLEVEL (shell.c) */

static void dos_print_error(void)
{
    dos_errorlevel = 1;
    printf("%s\n", dos_errmsg());
}

/* Split a possibly wildcarded argument into the directory part and the
 * last component: "MEM:\NOTES\*.TXT" -> "MEM:\NOTES\" and "*.TXT",
 * "MEMCARD:*.TXT" -> "MEMCARD:" and "*.TXT", "NOTES" -> "" and "NOTES".
 * The directory part keeps its device prefix and trailing backslash
 * (if any), so parsing it yields exactly the directory named; both
 * parts come out upper case, like the directory entries are stored. */
static void dos_split_wild(char *tail, char *dirpart, char *comp)
{
    int i, j, sep;

    /* the last ':' '\' or '/' ends the directory part */
    sep = -1;
    for (i = 0; tail[i] != '\0'; i++)
        if (tail[i] == ':' || tail[i] == '\\' || tail[i] == '/')
            sep = i;
    for (i = 0; i <= sep; i++)
        dirpart[i] = upch(tail[i]);
    dirpart[i] = '\0';
    i = sep + 1;
    j = 0;
    while (tail[i] != '\0' && j < DOS_LINE_MAX - 1) {
        comp[j] = upch(tail[i]);
        j++;
        i++;
    }
    comp[j] = '\0';
}

static void split_args(char *tail, char *a1, char *a2)
{
    int i = 0, j = 0;

    a1[0] = '\0';
    a2[0] = '\0';
    while (tail[i] != '\0' && tail[i] != ' ' && tail[i] != '\t') {
        if (j < DOS_LINE_MAX - 1) {
            a1[j] = tail[i];
            j++;
        }
        i++;
    }
    a1[j] = '\0';
    while (tail[i] == ' ' || tail[i] == '\t')
        i++;
    j = 0;
    while (tail[i] != '\0') {
        if (j < DOS_LINE_MAX - 1) {
            a2[j] = tail[i];
            j++;
        }
        i++;
    }
    a2[j] = '\0';
}

/* "FORMAT", "FORMAT MEM:", "FORMAT M:", "FORMAT RAM" -> the device;
 * 0: not a device name. An empty tail means the current device. */
static int parse_device_arg(char *tail, int *device)
{
    char dev[12];
    int i = 0, j = 0;

    while (tail[i] == ' ' || tail[i] == '\t')
        i++;
    if (tail[i] == '\0') {
        *device = dos_drive;
        return 1;
    }
    while (((tail[i] >= 'A' && tail[i] <= 'Z') ||
            (tail[i] >= 'a' && tail[i] <= 'z') ||
            (j > 0 && tail[i] >= '0' && tail[i] <= '9')) && j < 11) {
        dev[j] = upch(tail[i]);
        j++;
        i++;
    }
    if (tail[i] != ':' && tail[i] != '\0')
        return 0;
    dev[j] = '\0';
    *device = dos_dev_by_name(dev);
    if (*device < 0)
        return 0;
    return 1;
}

/* Can the device be read? Prints the reason when it cannot. */
static int dos_drive_usable(int device)
{
    if (dfs_state[device] == DOS_ST_ABSENT) {
        printf("%s is not mounted\n", dfs_devname(device));
        return 0;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        printf("No memory card in %s\n", dfs_devname(device));
        return 0;
    }
    if (dfs_state[device] == DOS_ST_BLANK) {
        printf("Card in %s is blank (use FDISK to prepare it)\n",
               dfs_devname(device));
        return 0;
    }
    if (dfs_state[device] == DOS_ST_FOREIGN && dfs_locked[device]) {
        printf("%s is %s-addressed: %s is not loaded\n",
               dfs_devname(device), dfs_drv[device]->unit,
               dfs_drv[device]->name);
        return 0;
    }
    if (dfs_state[device] == DOS_ST_FOREIGN) {
        printf("Card in %s belongs to another program\n",
               dfs_devname(device));
        return 0;
    }
    return 1;
}

static void cmd_cls(void)
{
    v32term_attr(0);
    v32term_clear();
    v32term_redraw();
    v32term_goto(0, 0);
}

static int dir_wide;            /* DIR /W */
static int dir_wcol;

/* one entry of a wide listing: 16-character cells, five to a line */
static void dir_wide_cell(char *text)
{
    char cell[96];
    int n = slen(text);
    int cells = (n + 16) / 16;

    if (dir_wcol > 0 && dir_wcol + cells > 5) {
        printf("\n");
        dir_wcol = 0;
    }
    ljust(cell, text, cells * 16);
    printf("%s", cell);
    dir_wcol += cells;
}

static void dir_wide_end(void)
{
    if (dir_wcol > 0)
        printf("\n");
    dir_wcol = 0;
}

/* DIR's /W, taken out of the tail. 0 (after saying so) for another switch. */
static int dir_switches(char *tail)
{
    int i = 0, j = 0, c;

    dir_wide = 0;
    dir_wcol = 0;
    while (tail[i] != '\0') {
        if (tail[i] == '/') {
            c = upch(tail[i + 1]);
            if (c != 'W' || (tail[i + 2] != '\0' && tail[i + 2] != ' ' &&
                             tail[i + 2] != '/')) {
                printf("Invalid switch\n");
                return 0;
            }
            dir_wide = 1;
            i += 2;
            continue;
        }
        tail[j++] = tail[i++];
    }
    tail[j] = '\0';
    while (j > 0 && tail[j - 1] == ' ')
        tail[--j] = '\0';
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
    path_last(dfs_dir[device][a].path, na);
    path_last(dfs_dir[device][b].path, nb);
    while (na[i] != '\0' && na[i] == nb[i])
        i++;
    return na[i] < nb[i];
}

static void cmd_dir(char *tail_in)
{
    char *tail;
    char targ[DOS_LINE_MAX];
    char wbuf[80];
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char listpath[DOS_MAX_PATH];
    char full[DOS_MAX_PATH];
    char shown[DOS_LINE_MAX];
    char name[DOS_MAX_PATH];
    char disp[24];
    char num[24];
    char num9[12];
    int device, i, n, haswild, usepat, single, files, dirs, words, listed;

    scopy(targ, tail_in);
    if (!dir_switches(targ))
        return;
    tail = targ;
    while (tail[0] == ' ')
        tail++;

    /* what to list: split off a wildcarded last component, if any */
    haswild = 0;
    dirarg[0] = '\0';
    comp[0] = '\0';
    if (tail[0] != '\0') {
        dos_split_wild(tail, dirarg, comp);
        for (i = 0; comp[i] != '\0'; i++)
            if (comp[i] == '*' || comp[i] == '?')
                haswild = 1;
    }
    if (!dos_parse_path(dirpath, &device, dirarg)) {
        dos_print_error();
        return;
    }
    if (!dos_drive_usable(device))
        return;

    single = -1;             /* entry to show alone, -1: list a directory */
    usepat = 0;              /* filter the listing through comp */
    scopy(listpath, dirpath);
    if (!haswild && comp[0] == '\0') {
        /* a directory was named (or nothing: the working directory) */
        if (dirpath[0] != '\0') {
            i = dfs_find(device, dirpath);
            if (i < 0) {
                printf("File not found\n");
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
                printf("Invalid path\n");
                return;
            }
            full[0] = '\\';            /* paths are kept as \A\B */
            scopy(full + 1, comp);
        } else {
            if (n + 1 + slen(comp) >= DOS_MAX_PATH) {
                printf("Invalid path\n");
                return;
            }
            scopy(full, dirpath);
            full[n] = '\\';
            scopy(full + n + 1, comp);
        }
        i = dfs_find(device, full);
        if (i < 0) {
            printf("File not found\n");
            return;
        }
        if (dfs_dir[device][i].size >= 0)
            single = i;
        else
            scopy(listpath, full);
    } else {
        /* wildcards: list dirpath's children that match comp */
        if (dirpath[0] != '\0') {
            i = dfs_find(device, dirpath);
            if (i < 0 || dfs_dir[device][i].size >= 0) {
                printf("Directory not found\n");
                return;
            }
        }
        usepat = 1;
    }

    printf("\n Volume in %s is %s\n", dfs_devname(device),
           dfs_volume(device));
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
    printf(" Directory of %s\n\n", shown);

    files = 0;
    dirs = 0;
    words = 0;
    listed = 0;
    if (single >= 0) {
        path_last(dfs_dir[device][single].path, name);
        ljust(disp, name, 20);
        comma_num(dfs_dir[device][single].size, num);
        rjust(num9, num, 9);
        if (dir_wide)
            dir_wide_cell(name);
        else
            printf("%s%s %ss\n", disp, num9, dfs_unit(device));
        files = 1;
        words = dfs_dir[device][single].size;
    } else {
        if (!usepat) {
            if (dir_wide) {
                dir_wide_cell("[.]");
                dir_wide_cell("[..]");
            } else {
                ljust(disp, ".", 20);
                printf("%s<DIR>\n", disp);
                ljust(disp, "..", 20);
                printf("%s<DIR>\n", disp);
            }
            dirs = 2;
        }
        /* the matches, directories first and each group in name order */
        for (i = 0; i < DFS_ENTRIES; i++) {
            if (dfs_dir[device][i].path[0] == '\0')
                continue;
            if (!path_list_child(dfs_dir[device][i].path, listpath, name))
                continue;
            if (usepat && !wild_match(comp, name))
                continue;
            for (n = listed; n > 0 && dir_before(device, i, dir_order[n - 1]); n--)
                dir_order[n] = dir_order[n - 1];
            dir_order[n] = i;
            listed++;
        }
        for (n = 0; n < listed; n++) {
            i = dir_order[n];
            path_list_child(dfs_dir[device][i].path, listpath, name);
            if (dfs_dir[device][i].size < 0) {
                if (dir_wide) {
                    scopy(wbuf, "[");
                    sappend(wbuf, name);
                    sappend(wbuf, "]");
                    dir_wide_cell(wbuf);
                } else {
                    ljust(disp, name, 20);
                    printf("%s<DIR>\n", disp);
                }
                dirs++;
            } else {
                ljust(disp, name, 20);
                comma_num(dfs_dir[device][i].size, num);
                rjust(num9, num, 9);
                if (dir_wide)
                    dir_wide_cell(name);
                else
                    printf("%s%s %ss\n", disp, num9, dfs_unit(device));
                files++;
                words += dfs_dir[device][i].size;
            }
        }
        if (usepat && listed == 0) {
            printf("File not found\n");
            return;
        }
    }

    dir_wide_end();
    printf("\n     %d file(s)", files);
    comma_num(words, num);
    printf(" %s %ss\n", num, dfs_unit(device));
    printf("     %d dir(s)\n", dirs);
    comma_num(dfs_free_words(device), num);
    printf("     %s %ss free\n", num, dfs_unit(device));
}

static void cmd_cd(char *tail)
{
    char cwd[DOS_MAX_PATH + 12];

    if (tail[0] == '\0') {
        dos_show_cwd(cwd);
        printf("%s\n", cwd);
        return;
    }
    if (dos_setcwd(tail) < 0)
        dos_print_error();
}

static void cmd_md(char *tail)
{
    if (tail[0] == '\0') {
        printf("Directory name required:  MD dirname\n");
        return;
    }
    if (dos_mkdir(tail) < 0)
        dos_print_error();
}

static void cmd_rd(char *tail)
{
    if (tail[0] == '\0') {
        printf("Directory name required:  RD dirname\n");
        return;
    }
    if (dos_rmdir(tail) < 0)
        dos_print_error();
}

static void cmd_type(char *name)
{
    int h, c, last;

    if (name[0] == '\0') {
        printf("File name required:  TYPE filename\n");
        return;
    }
    h = dos_fopen(name, 0);
    if (h < 0) {
        dos_print_error();
        return;
    }
    last = 0;
    for (;;) {
        c = dos_fgetc(h);
        if (c < 0)
            break;
        c &= 255;
        if (c == 13)
            c = 10;
        if (c == 10 && last == 10)
            continue;                       /* collapse CRLF */
        v32term_putc(c);
        if (c == 10)
            v32term_flush();
        last = c;
    }
    dos_fclose(h);
    if (last != 10)
        v32term_putc('\n');
}

/* copy one file; the bytes copied, or -1 (the error is set; a partial copy is removed) */
static int copy_file(char *src, char *dst)
{
    int h1, h2, c, n = 0, fail = 0;

    h1 = dos_fopen(src, 0);
    if (h1 < 0)
        return -1;
    h2 = dos_fopen(dst, 1);
    if (h2 < 0) {
        dos_fclose(h1);
        return -1;
    }
    for (;;) {
        c = dos_fgetc(h1);
        if (c < 0)
            break;
        if (dos_fputc(h2, c) < 0) {
            fail = 1;
            break;
        }
        n++;
    }
    dos_fclose(h1);
    if (dos_fclose(h2) < 0)
        fail = 1;
    if (fail) {
        dos_delete(dst);
        return -1;
    }
    return n;
}

/* "DEV:\dir\name": `name` in directory `dir` (a parsed path, may be empty) of `device` */
static void copy_join(char *out, int device, char *dir, char *name)
{
    scopy(out, dfs_devname(device));
    sappend(out, "\\");
    if (dir[0] != '\0') {
        sappend(out, dir);
        sappend(out, "\\");
    }
    sappend(out, name);
}

static void cmd_copy(char *tail)
{
    char src[DOS_LINE_MAX];
    char dst[DOS_LINE_MAX + 80];
    char name[DOS_MAX_PATH];
    char p1[DOS_MAX_PATH];
    char p2[DOS_MAX_PATH];
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char from[DOS_LINE_MAX + 80];
    int d1, d2, n, i, j, wild, files;

    split_args(tail, src, dst);
    if (src[0] == '\0' || dst[0] == '\0') {
        printf("Usage: COPY source destination   (source may have * and ?)\n");
        return;
    }
    wild = 0;
    for (i = 0; src[i] != '\0'; i++)
        if (src[i] == '*' || src[i] == '?')
            wild = 1;
    if (!dos_parse_path(p2, &d2, dst)) {
        dos_print_error();
        return;
    }
    /* is the destination a directory (or a device's root)? */
    i = p2[0] == '\0' ? 0 : dfs_find(d2, p2);
    j = p2[0] == '\0' || (i >= 0 && dfs_dir[d2][i].size < 0);

    if (!wild) {
        if (!dos_parse_path(p1, &d1, src)) {
            dos_print_error();
            return;
        }
        if (j) {                            /* into it, under the source's own name */
            path_last(p1, name);
            copy_join(dst, d2, p2, name);
            if (!dos_parse_path(p2, &d2, dst)) {
                dos_print_error();
                return;
            }
        }
        if (d1 == d2 && streq(p1, p2)) {
            printf("File cannot be copied onto itself\n");
            return;
        }
        n = copy_file(src, dst);
        if (n < 0) {
            dos_print_error();
            return;
        }
        printf("    %d byte(s) copied\n", n);
        return;
    }

    /* a pattern: every matching file of the directory, into the destination directory */
    if (!j) {
        printf("With * or ? the destination must be a directory or a device: COPY *.BAS R:\n");
        return;
    }
    dos_split_wild(src, dirarg, comp);
    if (!dos_parse_path(p1, &d1, dirarg)) {
        dos_print_error();
        return;
    }
    if (!dos_drive_usable(d1))
        return;
    files = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[d1][i].path[0] == '\0' || dfs_dir[d1][i].size < 0)
            continue;
        if (!path_list_child(dfs_dir[d1][i].path, p1, name))
            continue;
        if (!wild_match(comp, name))
            continue;
        if (d1 == d2 && streq(p1, p2))
            continue;                       /* a file onto itself */
        copy_join(from, d1, p1, name);
        copy_join(dst, d2, p2, name);
        printf("%s\n", name);
        if (copy_file(from, dst) < 0) {
            dos_print_error();
            break;
        }
        files++;
    }
    printf("%d file(s) copied\n", files);
}

static void cmd_del(char *name)
{
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char dname[DOS_MAX_PATH];
    int device, i, wild, n;

    if (name[0] == '\0') {
        printf("File name required:  DEL filename\n");
        return;
    }
    wild = 0;
    for (i = 0; name[i] != '\0'; i++)
        if (name[i] == '*' || name[i] == '?')
            wild = 1;
    if (!wild) {
        if (dos_delete(name) < 0)
            dos_print_error();
        return;
    }
    dos_split_wild(name, dirarg, comp);
    if (!dos_parse_path(dirpath, &device, dirarg)) {
        dos_print_error();
        return;
    }
    if (!dos_drive_usable(device))
        return;
    if (!dfs_writable(device)) {
        dos_print_error();
        return;
    }
    n = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[device][i].path[0] == '\0')
            continue;
        if (dfs_dir[device][i].size < 0)
            continue;                       /* directories survive DEL */
        if (!path_list_child(dfs_dir[device][i].path, dirpath, dname))
            continue;
        if (!wild_match(comp, dname))
            continue;
        dfs_dir[device][i].path[0] = '\0';
        n++;
    }
    if (n > 0)
        dfs_write_dir(device);
    printf("%d file(s) deleted\n", n);
}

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

static void cmd_ren(char *tail)
{
    char oldname[DOS_LINE_MAX];
    char newname[DOS_LINE_MAX];
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char name[DOS_MAX_PATH];
    char to[DOS_MAX_PATH];
    char from[DOS_MAX_PATH + 16];
    int i, wild, device, n;

    split_args(tail, oldname, newname);
    if (oldname[0] == '\0' || newname[0] == '\0') {
        printf("Usage: REN oldname newname   (REN *.BAS *.BAK)\n");
        return;
    }
    wild = 0;
    for (i = 0; oldname[i] != '\0'; i++)
        if (oldname[i] == '*' || oldname[i] == '?')
            wild = 1;
    if (!wild) {
        if (dos_rename(oldname, newname) < 0)
            dos_print_error();
        return;
    }
    for (i = 0; newname[i] != '\0'; i++)
        if (newname[i] == '\\' || newname[i] == '/' || newname[i] == ':') {
            printf("With * or ? the new name is a pattern in the same directory (REN *.BAS *.BAK)\n");
            return;
        }
    dos_split_wild(oldname, dirarg, comp);
    if (!dos_parse_path(dirpath, &device, dirarg)) {
        dos_print_error();
        return;
    }
    if (!dos_drive_usable(device))
        return;
    n = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[device][i].path[0] == '\0' || dfs_dir[device][i].size < 0)
            continue;
        if (!path_list_child(dfs_dir[device][i].path, dirpath, name))
            continue;
        if (!wild_match(comp, name))
            continue;
        ren_merge(to, newname, name);
        scopy(from, dfs_devname(device));
        sappend(from, dfs_dir[device][i].path);
        printf("%s -> %s\n", name, to);
        if (dos_rename(from, to) < 0) {
            dos_print_error();
            break;
        }
        n++;
    }
    printf("%d file(s) renamed\n", n);
}

static void cmd_free(void)
{
    char num[24];
    int device = dos_drive;
    int i, n, files = 0, bytes = 0, total, free_;

    if (!dos_drive_usable(device))
        return;
    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS) {
        n = 0;
        for (i = 0; i < DFS_ENTRIES; i++)
            if (dfs_dir[device][i].path[0] != '\0')
                n += dfs_dir[device][i].size;
        printf("    %s is read-only, %d word(s) of files\n",
               dfs_devname(device), n);
        return;
    }
    comma_num(dfs_free_words(device), num);
    printf("    %s %ss free on %s\n", num, dfs_unit(device),
           dfs_devname(device));
    comma_num(dfs_total(device) - dfs_dstart(device), num);
    printf("    of %s %ss usable\n", num, dfs_unit(device));
    for (i = 0; i < DFS_ENTRIES; i++)
        if (dfs_dir[device][i].path[0] != '\0' && dfs_dir[device][i].size >= 0) {
            files++;
            bytes += dfs_dir[device][i].size;
        }
    total = dfs_total(device) - dfs_dstart(device);
    free_ = dfs_free_words(device);
    comma_num(bytes, num);
    printf("    %s %ss in %d file(s)\n", num, dfs_unit(device), files);
    n = total - free_ - bytes;
    if (n < 0)
        n = -n;
    if (n > total / 20 + 64)
        printf("    (compressed: free is estimated at the ratio the files get so far)\n");
}

/* Take /B, /W and /S[n] out of a FORMAT command line: tail loses the
 * switches. Returns 1 for /B (byte-addressed), 0 for /W (word-addressed), -1
 * for neither, -2 for a switch it does not know; *space is n for /Sn (3 for
 * /S alone: compressed to n:1, 2 to 6), 0 for /S0 (not compressed), -1 when
 * there is no /S. */
static int format_switch(char *tail, int *space)
{
    char rest[DOS_LINE_MAX];
    int i = 0, j = 0, mode = -1;

    *space = -1;
    while (tail[i] != '\0') {
        if (tail[i] == '/' && upch(tail[i + 1]) == 'S') {
            i += 2;
            if (tail[i] >= '0' && tail[i] <= '9') {
                *space = tail[i] - '0';
                i++;
            } else {
                *space = 3;
            }
            if (*space == 1 || *space > 6 || (tail[i] != '\0' && tail[i] != ' ' && tail[i] != '\t'))
                return -2;
            continue;
        }
        if (tail[i] == '/') {
            if ((upch(tail[i + 1]) == 'B' || upch(tail[i + 1]) == 'W') &&
                (tail[i + 2] == '\0' || tail[i + 2] == ' ' ||
                 tail[i + 2] == '\t'))
                mode = upch(tail[i + 1]) == 'B';
            else
                return -2;
            i += 2;
            continue;
        }
        rest[j] = tail[i];
        j++;
        i++;
    }
    rest[j] = '\0';
    scopy(tail, rest);
    return mode;
}

static void cmd_format(char *tail)
{
    int device, c, mode, space;
    struct dos_driver *lay;

    mode = format_switch(tail, &space);
    if (mode == -2 || !parse_device_arg(tail, &device)) {
        printf("Usage: FORMAT MEM: [/B | /W] [/S[n]]   or  FORMAT RAM: [/B | /W]\n");
        printf("  /S makes a compressed volume (n:1, 2 to 6, default 3; /S0 a plain one)\n");
        return;
    }
    if (dfs_state[device] == DOS_ST_ABSENT) {
        printf("%s is not mounted\n", dfs_devname(device));
        return;
    }
    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS) {
        printf("%s is read-only\n", dfs_devname(device));
        return;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        printf("No memory card in %s\n", dfs_devname(device));
        return;
    }
    if (space > 0) {
        lay = dos_driver_for_format(DFS_VERSION_SPACE);
        if (!dfs_is_card(device)) {
            printf("Only a memory card volume can be compressed\n");
            return;
        }
        if (device == dos_boot_dev) {
            printf("%s is the boot device and cannot be compressed\n", dfs_devname(device));
            return;
        }
        if (lay == 0 || !lay->loaded || lay->serves == 0 || !lay->serves(device)) {
            printf("SPACESAVE.SYS is not loaded for %s\n", dfs_devname(device));
            return;
        }
    }
    if (mode == 1 && dos_driver_serving(device) == 0) {
        printf("BYTEADDR.SYS is not loaded for %s (see C:\\BYTEADDR.TXT)\n",
               dfs_devname(device));
        return;
    }
    printf("\nAll data on %s will be lost!\n", dfs_devname(device));
    printf("Proceed with format (Y/N)? ");
    v32term_flush();
    c = v32dos_getkey();
    if (c == 'y' || c == 'Y') {
        dfs_format_mode = mode;
        dfs_format_space = space;
        dfs_format(device);
        dfs_format_mode = -1;
        dfs_format_space = -1;
        dos_cwd[device][0] = '\0';
        if (dfs_state[device] != DOS_ST_READY) {
            printf("Y\n\n%s\n", dos_errmsg());
        } else {
            printf("Y\n\nFormat complete (%s-addressed%s).\n", dfs_unit(device),
                   dfs_layer[device] != 0 ? ", compressed" : "");
        }
    } else {
        printf("N\nFormat cancelled.\n");
    }
}

static void fdisk_status(int device)
{
    char num[24];
    char disp[12];
    int i, n;

    ljust(disp, dfs_devname(device), 8);
    if (device == DOS_DEV_BIOS && dfs_state[device] == DOS_ST_ABSENT) {
        printf("%s not present (no V32BIOS)\n", disp);
        return;
    }
    if (device == DOS_DEV_BIOS || device == DOS_DEV_CART) {
        n = 0;
        for (i = 0; i < DFS_ENTRIES; i++)
            if (dfs_dir[device][i].path[0] != '\0')
                n++;
        printf("%s %s, read-only, %d file(s)\n", disp,
               device == DOS_DEV_BIOS ? "BIOS ROM" : "cartridge", n);
        return;
    }
    if (dfs_is_ram(device)) {
        comma_num(dfs_free_words(device), num);
        printf("%s RAM disk, %s %ss free, lost at power off\n",
               disp, num, dfs_unit(device));
        return;
    }
    /* a volume of the memory card */
    if (dfs_state[device] == DOS_ST_READY) {
        comma_num(dfs_free_words(device), num);
        printf("%s memory card%s%s, %s %ss free\n", disp,
               card_parted ? " partition" : "",
               dfs_layer[device] != 0 ? " (compressed)" : "", num, dfs_unit(device));
        return;
    }
    if (dfs_state[device] == DOS_ST_NOCARD)
        printf("%s no memory card\n", disp);
    else if (dfs_state[device] == DOS_ST_BLANK)
        printf("%s blank %s (prepare it here)\n", disp,
               card_parted ? "partition" : "card");
    else if (dfs_locked[device] && dfs_drv[device]->format == DFS_VERSION_SPACE)
        printf("%s compressed volume (needs %s)\n", disp, dfs_drv[device]->name);
    else if (dfs_locked[device])
        printf("%s %s-addressed card (needs %s)\n", disp,
               dfs_drv[device]->unit, dfs_drv[device]->name);
    else if (dfs_state[device] == DOS_ST_ABSENT)
        printf("%s partitioned card, no volume (partition it here)\n", disp);
    else if (card_parted)
        printf("%s partitioned card, boot sector damaged\n", disp);
    else
        printf("%s another program's card\n", disp);
}

/* The boot image on the card, one line (for a partitioned card). */
static void fdisk_boot_line(void)
{
    int bs[BOOT_HEADER];
    int bootsz, magic;

    if (card_read_boot(bs, &bootsz) <= 0)
        return;
    card_read_data((char *)&magic, SET_START, 1);
    printf("         BIOS settings: %s; v32dev mailbox: last %d words\n",
           magic == SET_MAGIC ? "saved" : "none yet", CARD_V32DEV);
    if (bs[3] <= 0)
        printf("         boot image: none (SYS file installs one)\n");
    else
        printf("         boot image: %d words, %s\n", bs[3],
               bs[1] == BOOT_RELOC ? "relocatable" : "fixed address");
}

/* every device, the way FDISK and the boot banner list them: the card's
 * volumes, the RAM disk, the cartridge, the BIOS */
static void fdisk_show_all(void)
{
    int d;

    fdisk_status(DOS_DEV_MEM);
    if (card_parted)
        fdisk_boot_line();
    for (d = DOS_DEV_MEM2; d <= DOS_DEV_MEM4; d++)
        if (dfs_state[d] != DOS_ST_ABSENT)
            fdisk_status(d);
    fdisk_status(DOS_DEV_RAM);
    for (d = DOS_DEV_RAM1; d <= DOS_DEV_RAM7; d++)
        if (dfs_state[d] != DOS_ST_ABSENT)
            fdisk_status(d);
    fdisk_status(DOS_DEV_CART);
    fdisk_status(DOS_DEV_BIOS);
}

/* A size typed at FDISK: digits, then K (x 1024) or nothing (words); ENTER
 * alone is 0, "an equal share". -1 if it is not a size. */
static int fdisk_size(char *s)
{
    int n = 0, i = 0;

    while (s[i] == ' ')
        i++;
    if (s[i] == '\0')
        return 0;
    if (s[i] < '0' || s[i] > '9')
        return -1;
    while (s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        if (n > 300000)
            return -1;
        i++;
    }
    if (s[i] == 'k' || s[i] == 'K') {
        n *= 1024;
        i++;
    }
    while (s[i] == ' ')
        i++;
    if (s[i] != '\0' || n > CARD_WORDS)
        return -1;
    return n;
}

/* FDISK's P: lay the card out as one plain volume or as 1-4 partitions,
 * each of a size typed in or an equal share of what is left */
static void fdisk_partition(void)
{
    int c, count, i, n;
    int size[DOS_VOLUMES];
    int mode[DOS_VOLUMES];
    char line[24];
    char num[24];

    if (dfs_state[DOS_DEV_MEM] == DOS_ST_NOCARD) {
        printf("No memory card in MEM:\n");
        return;
    }
    printf("\nPartition the memory card\n");
    printf("  0      one plain volume, MEM:, no boot area and no settings\n");
    printf("  1 - 4  a settings block, a boot area and that many volumes:\n");
    printf("         MEM:, MEM2:, MEM3:, MEM4:\n");
    printf("A boot image and the BIOS settings are kept; all files are lost.\n");
    printf("Number of partitions (0-4, ENTER to cancel)? ");
    v32term_flush();
    c = v32dos_getkey();
    if (c < '0' || c > '4') {
        printf("\nCancelled.\n");
        return;
    }
    count = c - '0';
    printf("%d\n", count);
    for (i = 0; i < DOS_VOLUMES; i++) {
        size[i] = 0;
        mode[i] = 0;
    }
    if (count > 0) {
        comma_num(CARD_USABLE - PART_FIRST, num);
        printf("The partitions share %s words. Type a size (words, or K for\n", num);
        printf("1024 words; at least %d K) or ENTER for an equal share of the rest.\n",
               PART_MIN / 1024);
        for (i = 0; i < count; i++) {
            printf("  %s ? ", dfs_devname(i == 0 ? DOS_DEV_MEM : DOS_DEV_MEM2 + i - 1));
            v32term_flush();
            dos_read_line(line, 24);
            n = fdisk_size(line);
            if (n < 0 || (n > 0 && n < PART_MIN)) {
                printf("That is not a size. Cancelled.\n");
                return;
            }
            size[i] = n;
            if (dos_driver_serving(DOS_DEV_MEM) != 0) {
                printf("      byte-addressed (Y/N, ENTER = N)? ");
                v32term_flush();
                c = v32dos_getkey();
                mode[i] = (c == 'y' || c == 'Y') ? 1 : 0;
                printf("%c\n", mode[i] ? 'Y' : 'N');
            }
        }
    }
    printf("All data on the memory card will be lost! Proceed (Y/N)? ");
    v32term_flush();
    c = v32dos_getkey();
    if (c != 'y' && c != 'Y') {
        printf("N\nCancelled.\n");
        return;
    }
    printf("Y\n");
    if (card_partition(count, size, mode)) {
        dos_cwd[DOS_DEV_MEM][0] = '\0';
        dos_cwd[DOS_DEV_MEM2][0] = '\0';
        dos_cwd[DOS_DEV_MEM3][0] = '\0';
        dos_cwd[DOS_DEV_MEM4][0] = '\0';
        if (dfs_is_card(dos_drive) && dfs_state[dos_drive] == DOS_ST_ABSENT)
            dos_drive = DOS_DEV_MEM;
        printf("Card prepared: %d volume(s).\n", count == 0 ? 1 : count);
    } else {
        printf("The card could not be prepared (the sizes do not fit?).\n");
    }
}

/* T: the partition table of the memory card, entry by entry, and where each volume lives */
static void fdisk_table(void)
{
    int bs[BOOT_HEADER];
    int bootsz, p, k, v, d, n;
    int *e;
    char num[24];
    char num2[24];
    char kind[24];

    if (!card_is_connected()) {
        printf("No memory card in MEM:\n");
        return;
    }
    n = card_read_boot(bs, &bootsz);
    comma_num(CARD_USABLE, num);
    if (n == 0) {
        printf("The card is not partitioned: one volume, MEM:, words 0..%d (%s words).\n",
               CARD_USABLE - 1, num);
        printf("P partitions it (a settings block, a boot area and up to four volumes).\n");
        return;
    }
    if (n < 0) {
        printf("The card says it is partitioned, but its boot sector is damaged.\n");
        printf("P partitions it again.\n");
        return;
    }
    printf("Partitioned card (layout v4): %s words usable + a %d-word v32dev mailbox\n",
           num, CARD_V32DEV);
    printf("  words %d..%d  header, BIOS settings (%d words)\n", 0, BOOT_START - 1, SET_WORDS);
    printf("  words %d..%d  boot sector (%d words used)\n", BOOT_START, BOOT_START + bootsz - 1,
           bootsz);
    printf("\n  #  type      volume  addressing  first word    words  of the card\n");
    k = 0;
    for (p = 0; p < BOOT_PARTS; p++) {
        e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS;
        if (e[0] == PART_NONE)
            continue;
        comma_num(e[1], num);
        comma_num(e[2], num2);
        if (e[0] == PART_DFS) {
            scopy(kind, "V32DOS");
            if (k < DOS_VOLUMES) {
                d = k == 0 ? DOS_DEV_MEM : DOS_DEV_MEM2 + k - 1;
                k++;
                v = 0;
                card_read_data((char *)&v, e[1] + 21, 1);
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  %d%%\n", p + 1, kind, dfs_devname(d),
                       v == DFS_VERSION_BYTE ? "byte" : v == DFS_VERSION_SPACE ? "compressed" :
                       v == DFS_VERSION ? "word" : dfs_state[d] == DOS_ST_BLANK ? "blank" : "?",
                       num, num2, (int)(e[2] / (CARD_USABLE / 100)));
            } else {
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (not mounted: V32DOS has 4 volumes)\n",
                       p + 1, kind, "-", "-", num, num2);
            }
        } else if (e[0] == PART_V32DEV) {
            printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (v32dev's, left alone)\n", p + 1, "v32dev",
                   "-", "-", num, num2);
        } else {
            printf(" %2d  type %-3d  %-6s  %-10s  %10s %8s\n", p + 1, e[0], "-", "-", num, num2);
        }
    }
    if (k == 0)
        printf("  (no V32DOS volumes: P partitions the card)\n");
}

static void cmd_fdisk(void)
{
    int c, device;

    printf("\nV32DOS device setup\n");
    for (;;) {
        dfs_mount(DOS_DEV_MEM);   /* pick up a card inserted meanwhile */
        printf("\n");
        fdisk_show_all();
        printf("\nM,2-4,R = prepare MEM:/MEM2:..MEM4:/RAM:   P = partition   T = table\n");
        printf("Which (ENTER to leave FDISK)? ");
        v32term_flush();
        c = v32dos_getkey();
        if (c == 13 || c == 10 || c == 27) {
            printf("\n");
            return;
        }
        if (c == 'p' || c == 'P') {
            printf("P\n");
            fdisk_partition();
            continue;
        }
        if (c == 't' || c == 'T') {
            printf("T\n\n");
            fdisk_table();
            continue;
        }
        if (c == 'm' || c == 'M')
            device = DOS_DEV_MEM;
        else if (c == 'r' || c == 'R')
            device = DOS_DEV_RAM;
        else if (c == '2')
            device = DOS_DEV_MEM2;
        else if (c == '3')
            device = DOS_DEV_MEM3;
        else if (c == '4')
            device = DOS_DEV_MEM4;
        else {
            printf("\n");
            continue;
        }
        printf("%s\n", dfs_devname(device));
        if (dfs_state[device] == DOS_ST_NOCARD) {
            printf("No memory card in %s\n", dfs_devname(device));
            continue;
        }
        if (dfs_state[device] == DOS_ST_ABSENT && !dfs_is_ram(device)) {
            printf("%s is not a volume of this card (P partitions the card)\n",
                   dfs_devname(device));
            continue;
        }
        printf("All data on %s will be lost! Proceed (Y/N)? ",
               dfs_devname(device));
        v32term_flush();
        c = v32dos_getkey();
        if (c == 'y' || c == 'Y') {
            printf("Y\n");
            dfs_format(device);
            dos_cwd[device][0] = '\0';
            printf("%s prepared (%s-addressed).\n", dfs_devname(device),
                   dfs_unit(device));
        } else {
            printf("N\nFormat cancelled.\n");
        }
    }
}

static void two_digits(int n)
{
    if (n < 10)
        v32term_putc('0');
    printf("%d", n);
}

static void cmd_date(void)
{
    time_t t;
    struct tm *now;

    t = time(NULL);
    now = localtime(&t);
    printf("Current date is ");
    two_digits(now->tm_mon + 1);
    v32term_putc('-');
    two_digits(now->tm_mday);
    v32term_putc('-');
    printf("%d\n", now->tm_year + 1900);
}

static void cmd_time(void)
{
    time_t t;
    struct tm *now;

    t = time(NULL);
    now = localtime(&t);
    printf("Current time is ");
    two_digits(now->tm_hour);
    v32term_putc(':');
    two_digits(now->tm_min);
    v32term_putc(':');
    two_digits(now->tm_sec);
    v32term_putc('\n');
}

static void cmd_ver(void)
{
    printf("\nV32DOS Version %s\n", DOS_VERSION);
    printf("Vircon32 Disk Operating System\n");
    printf("Keyboard through v32io (v32kbd)\n");
    printf("Devices: MEM: (MEM2:-MEM4:) memory card, R: RAM disk, C: cartridge,\n");
    if (dfs_state[DOS_DEV_BIOS] == DOS_ST_ABSENT)
        printf("B: BIOS ROM disk (needs V32BIOS: not present)\n");
    else
        printf("B: BIOS ROM disk (read-only)\n");
}

static void cmd_echo(char *tail)
{
    if (tail[0] == '\0')
        v32term_putc('\n');
    else
        printf("%s\n", tail);
}

static void cmd_kbd(char *tail)
{
    int n;

    if (tail[0] == '\0') {
        if (kbd_connected())
            printf("v32kbd device on gamepad port %d (Gamepad %d): connected\n",
                   kbd_port, kbd_port + 1);
        else
            printf("No device on gamepad port %d (Gamepad %d).\n",
                   kbd_port, kbd_port + 1);
        printf("Change it with: KBD 0-3\n");
        return;
    }
    n = atoi(tail);
    if (n < 0 || n > 3) {
        printf("Port must be 0 to 3\n");
        return;
    }
    kbd_reset(n);
    printf("Keyboard port set to %d (Gamepad %d)\n", n, n + 1);
}

static void cmd_help(void)
{
    printf("\nAvailable commands:\n");
    printf("  CLS     Clear the screen\n");
    printf("  DIR     List a directory:  DIR RAM:  DIR \\NOTES  DIR *.TXT  DIR /W\n");
    printf("  CD      Show or change directory:  CD \\NOTES\n");
    printf("  MD      Create a directory:  MD \\NOTES\n");
    printf("  RD      Remove an empty directory\n");
    printf("  TYPE    Show a text file:  TYPE README.TXT\n");
    printf("  EDIT    Edit a text file:  EDIT MEM:\\NOTES.TXT\n");
    printf("  BASIC   Run a BASIC program:  BASIC SNAKE.BAS\n");
    printf("  COPY    Copy files:  COPY C:\\README.TXT MEM:   COPY *.BAS R:\n");
    printf("  MOVE    Move or rename files:  MOVE GORILLA.BAS ..\n");
    printf("  DEL     Delete files (wildcards allowed)\n");
    printf("  REN     Rename files:  REN old new   REN *.BAS *.BAK\n");
    printf("  FREE    Show free space on the current device\n");
    printf("  MEM     Show how RAM is used (heap, RAM disks)\n");
    printf("  SETUP   Install V32DOS on the memory card\n");
    printf("  FORMAT  Prepare a device:  FORMAT MEM: [/B or /W]\n");
    printf("  FDISK   Show the devices, prepare MEM: or RAM:\n");
    printf("  BYTEADDR  Byte addressing, 4x the room:  BYTEADDR ON\n");
    printf("  DATE    Show the current date\n");
    printf("  TIME    Show the current time\n");
    printf("  ECHO    Print text\n");
    printf("  KBD     Show or set the keyboard's gamepad port\n");
    printf("  VER     Show the V32DOS version\n");
    printf("  PATH    Show or set where commands are looked for\n");
    printf("  SET     Show or set variables for batch files:  SET NAME=value\n");
    printf("  EXIT    Restart the cartridge\n");
    printf("\nEach command is a file: DIR C:\\DOS lists them.\n");
    printf("\nDevices:\n");
    printf("  M:   MEM/CARD:   the memory card, kept between sessions\n");
    printf("  R:   RAM:        the RAM disk, emptied at power off\n");
    printf("  C:   CART:       this install disk (read-only)\n");
    printf("  B:   BIOS:       the BIOS ROM disk (read-only; with V32BIOS)\n");
    printf("A device name typed alone switches devices.\n");
    printf("The up arrow recalls the previous command.\n");
}
