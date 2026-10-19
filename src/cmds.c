/* ****************************************************************************
 *  v32dos-cmds.c -- the V32DOS commands (V32DOS 1.1), included by v32dos.c.
 *
 *  Everything the user can type except EDIT (in v32dos-edit.c) and
 *  BASIC (in v32dos-basic.c): DIR CD MD
 *  RD TYPE COPY DEL REN FREE FORMAT FDISK CLS DATE TIME ECHO KBD VER HELP
 *  (BYTEADDR is in v32dos-byteaddr.c),
 *  working on the devices MEM: (memory card), R: (RAM disk) and C: (the
 *  read-only install disk in the cartridge) through the file layer of
 *  v32dos-fs.c. BIOS: is recognized but not mounted.
 *
 *  Needs: the configuration defines, the string helpers (upch scopy
 *  sappend streq slen comma_num ljust rjust wild_match), the keyboard
 *  (v32dos_getkey) and the file system of v32dos-fs.c.
 * ****************************************************************************/

static void dos_print_error(void)
{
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
    int i, j, colon, slash;

    colon = -1;
    slash = -1;
    for (i = 0; tail[i] != '\0'; i++) {
        if (tail[i] == ':')
            colon = i;
        if ((tail[i] == '\\' || tail[i] == '/') && slash < 0)
            slash = i;
    }
    i = 0;
    if (colon >= 0 && (slash < 0 || colon < slash)) {
        /* a device prefix stays with the dir part */
        for (i = 0; i <= colon; i++)
            dirpart[i] = upch(tail[i]);
        dirpart[i] = '\0';
        i = colon + 1;
    } else if (slash >= 0) {
        for (i = 0; i <= slash; i++)
            dirpart[i] = upch(tail[i]);
        dirpart[i] = '\0';
        i = slash + 1;
    } else {
        dirpart[0] = '\0';
    }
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
            (tail[i] >= 'a' && tail[i] <= 'z')) && j < 11) {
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

static void cmd_dir(char *tail)
{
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
            if (slen(comp) >= DOS_MAX_PATH) {
                printf("Invalid path\n");
                return;
            }
            scopy(full, comp);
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
        printf("%s%s %ss\n", disp, num9, dfs_unit(device));
        files = 1;
        words = dfs_dir[device][single].size;
    } else {
        if (!usepat) {
            ljust(disp, ".", 20);
            printf("%s<DIR>\n", disp);
            ljust(disp, "..", 20);
            printf("%s<DIR>\n", disp);
            dirs = 2;
        }
        for (i = 0; i < DFS_ENTRIES; i++) {
            if (dfs_dir[device][i].path[0] == '\0')
                continue;
            if (!path_list_child(dfs_dir[device][i].path, listpath, name))
                continue;
            if (usepat && !wild_match(comp, name))
                continue;
            listed++;
            if (dfs_dir[device][i].size < 0) {
                ljust(disp, name, 20);
                printf("%s<DIR>\n", disp);
                dirs++;
            } else {
                ljust(disp, name, 20);
                comma_num(dfs_dir[device][i].size, num);
                rjust(num9, num, 9);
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

static void cmd_copy(char *tail)
{
    char src[DOS_LINE_MAX];
    char dst[DOS_LINE_MAX];
    char p1[DOS_MAX_PATH];
    char p2[DOS_MAX_PATH];
    int d1, d2, h1, h2, c, n, fail;

    split_args(tail, src, dst);
    if (src[0] == '\0' || dst[0] == '\0') {
        printf("Usage: COPY source destination\n");
        return;
    }
    if (!dos_parse_path(p1, &d1, src)) {
        dos_print_error();
        return;
    }
    if (!dos_parse_path(p2, &d2, dst)) {
        dos_print_error();
        return;
    }
    if (d1 == d2 && streq(p1, p2)) {
        printf("File cannot be copied onto itself\n");
        return;
    }
    h1 = dos_fopen(src, 0);
    if (h1 < 0) {
        dos_print_error();
        return;
    }
    h2 = dos_fopen(dst, 1);
    if (h2 < 0) {
        dos_fclose(h1);
        dos_print_error();
        return;
    }
    n = 0;
    fail = 0;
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
        dos_print_error();
        return;
    }
    printf("    %d byte(s) copied\n", n);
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

static void cmd_ren(char *tail)
{
    char oldname[DOS_LINE_MAX];
    char newname[DOS_LINE_MAX];

    split_args(tail, oldname, newname);
    if (oldname[0] == '\0' || newname[0] == '\0') {
        printf("Usage: REN oldname newname\n");
        return;
    }
    if (dos_rename(oldname, newname) < 0)
        dos_print_error();
}

static void cmd_free(void)
{
    char num[24];
    int device = dos_drive;
    int i, n;

    if (!dos_drive_usable(device))
        return;
    if (device == DOS_DEV_CART) {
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
}

/* Take /B and /W out of a FORMAT command line: tail loses the switches.
 * Returns 1 for /B (byte-addressed), 0 for /W (word-addressed), -1 for
 * neither, -2 for a switch it does not know. */
static int format_switch(char *tail)
{
    char rest[DOS_LINE_MAX];
    int i = 0, j = 0, mode = -1;

    while (tail[i] != '\0') {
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
    int device, c, mode;

    mode = format_switch(tail);
    if (mode == -2 || !parse_device_arg(tail, &device)) {
        printf("Usage: FORMAT MEM: [/B | /W]  or  FORMAT RAM: [/B | /W]\n");
        return;
    }
    if (dfs_state[device] == DOS_ST_ABSENT) {
        printf("%s is not mounted\n", dfs_devname(device));
        return;
    }
    if (device == DOS_DEV_CART) {
        printf("%s is read-only\n", dfs_devname(device));
        return;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        printf("No memory card in %s\n", dfs_devname(device));
        return;
    }
    if (mode == 1 && dos_driver_serving(device) == 0) {
        printf("BYTEADDR.SYS is not loaded for %s (see C:\\BYTEADDR.SYS)\n",
               dfs_devname(device));
        return;
    }
    printf("\nAll data on %s will be lost!\n", dfs_devname(device));
    printf("Proceed with format (Y/N)? ");
    v32term_flush();
    c = v32dos_getkey();
    if (c == 'y' || c == 'Y') {
        dfs_format_mode = mode;
        dfs_format(device);
        dfs_format_mode = -1;
        dos_cwd[device][0] = '\0';
        printf("Y\n\nFormat complete (%s-addressed).\n", dfs_unit(device));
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
    if (device == DOS_DEV_BIOS) {
        printf("%s not mounted\n", disp);
        return;
    }
    if (device == DOS_DEV_CART) {
        n = 0;
        for (i = 0; i < DFS_ENTRIES; i++)
            if (dfs_dir[device][i].path[0] != '\0')
                n++;
        printf("%s cartridge, read-only, %d file(s)\n", disp, n);
        return;
    }
    if (device == DOS_DEV_RAM) {
        comma_num(dfs_free_words(device), num);
        printf("%s RAM disk, %s %ss free, lost at power off\n",
               disp, num, dfs_unit(device));
        return;
    }
    /* MEM: */
    if (dfs_state[device] == DOS_ST_READY) {
        comma_num(dfs_free_words(device), num);
        printf("%s memory card, %s %ss free\n", disp, num,
               dfs_unit(device));
        return;
    }
    if (dfs_state[device] == DOS_ST_NOCARD)
        printf("%s no memory card\n", disp);
    else if (dfs_state[device] == DOS_ST_BLANK)
        printf("%s blank card (prepare it here)\n", disp);
    else if (dfs_locked[device])
        printf("%s %s-addressed card (needs %s)\n", disp,
               dfs_drv[device]->unit, dfs_drv[device]->name);
    else
        printf("%s another program's card\n", disp);
}

static void cmd_fdisk(void)
{
    int c, device;

    printf("\nV32DOS device setup\n");
    for (;;) {
        dfs_mount(DOS_DEV_MEM);   /* pick up a card inserted meanwhile */
        printf("\n");
        fdisk_status(DOS_DEV_MEM);
        fdisk_status(DOS_DEV_RAM);
        fdisk_status(DOS_DEV_CART);
        fdisk_status(DOS_DEV_BIOS);
        printf("\nPrepare which device (M=MEM: R=RAM:, ENTER to leave FDISK)? ");
        v32term_flush();
        c = v32dos_getkey();
        if (c == 13 || c == 10 || c == 27) {
            printf("\n");
            return;
        }
        if (c == 'm' || c == 'M')
            device = DOS_DEV_MEM;
        else if (c == 'r' || c == 'R')
            device = DOS_DEV_RAM;
        else {
            printf("\n");
            continue;
        }
        printf("%s\n", dfs_devname(device));
        if (dfs_state[device] == DOS_ST_NOCARD) {
            printf("No memory card in %s\n", dfs_devname(device));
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
    printf("Devices: MEM: memory card, R: RAM disk, C: cartridge,\n");
    printf("B: BIOS (not mounted)\n");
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
    printf("  DIR     List a directory:  DIR RAM:  DIR \\NOTES  DIR *.TXT\n");
    printf("  CD      Show or change directory:  CD \\NOTES\n");
    printf("  MD      Create a directory:  MD \\NOTES\n");
    printf("  RD      Remove an empty directory\n");
    printf("  TYPE    Show a text file:  TYPE README.TXT\n");
    printf("  EDIT    Edit a text file:  EDIT MEM:\\NOTES.TXT\n");
    printf("  BASIC   Run a BASIC program:  BASIC SNAKE.BAS\n");
    printf("  COPY    Copy a file:  COPY C:\\README.TXT MEM:\n");
    printf("  DEL     Delete files (wildcards allowed)\n");
    printf("  REN     Rename a file:  REN old new\n");
    printf("  FREE    Show free space on the current device\n");
    printf("  FORMAT  Prepare a device:  FORMAT MEM: [/B or /W]\n");
    printf("  FDISK   Show the devices, prepare MEM: or RAM:\n");
    printf("  BYTEADDR  Byte addressing, 4x the room:  BYTEADDR ON\n");
    printf("  DATE    Show the current date\n");
    printf("  TIME    Show the current time\n");
    printf("  ECHO    Print text\n");
    printf("  KBD     Show or set the keyboard's gamepad port\n");
    printf("  VER     Show the V32DOS version\n");
    printf("  EXIT    Restart the cartridge\n");
    printf("\nDevices:\n");
    printf("  M:   MEM/CARD:   the memory card, kept between sessions\n");
    printf("  R:   RAM:        the RAM disk, emptied at power off\n");
    printf("  C:   CART:       this install disk (read-only)\n");
    printf("  B:   BIOS:       the console BIOS (not mounted)\n");
    printf("A device name typed alone switches devices.\n");
    printf("The up arrow recalls the previous command.\n");
}
