/* ****************************************************************************
 *  V32DOS-config.c -- CONFIG.SYS, read at every boot. Included by V32DOS.c
 *  after byteaddr.c.
 *
 *  CONFIG.SYS is looked for in the root of the boot device (MEM: when a
 *  prepared card is in the slot, else CART:) and read BEFORE the banner
 *  lists the devices and before AUTOEXEC.BAT runs. A line is one of:
 *
 *    REM text                    a comment (so is a line starting with ;)
 *    DEVICE=BYTEADDR.SYS [/MEM] [/RAM]
 *                                switch the BYTEADDR.SYS driver on (see
 *                                byteaddr.c); a path before the name
 *                                (C:\BYTEADDR.SYS) is accepted and ignored,
 *                                the driver being built into the cartridge
 *    DEVICE=MEM:                 a device name alone: the default device
 *                                once the boot is done (as the CONFIG.SYS
 *                                on the install disk has always said)
 *
 *    RAMDISK=[name,]size         make a RAM disk of size words (K and M
 *                                suffixes): RAMDISK=256K sizes RAM:,
 *                                RAMDISK=RAM2,64K makes RAM2:; a size of 0
 *                                takes a named disk away
 *
 *    BOOT=device                 carry on from another device: once this file
 *                                is done, that device (a partition of a host
 *                                disk, DISK:, say, after DEVICE=V32DEV.SYS
 *                                made it) becomes the boot device, its
 *                                CONFIG.SYS is run, and then its AUTOEXEC.BAT
 *                                and COMMAND.COM. Only the first BOOT= counts
 *                                and a BOOT= on the second device is ignored
 *
 *    PATH=dir;dir;...            the command search path, as the PATH command
 *                                sets it (the default is M:\DOS;C:\DOS): a
 *                                card that holds its commands puts them first,
 *                                and PATH=M:\DOS;B:\DOS;C:\DOS also searches
 *                                the BIOS ROM disk. PATH=; empties it
 *
 *  Anything else is reported ("Unrecognized command in CONFIG.SYS") and
 *  skipped. The file is read whole first, from the boot device even when it
 *  is a byte-addressed card that is still locked, since the driver that
 *  unlocks it is named in this very file.
 * ****************************************************************************/

static void sh_cmd_path(char *tail);        /* src/shell.c: the PATH command */

static char cfg_buf[CFG_MAX + 1];
static char dos_shell_path[DOS_LINE_MAX];   /* SHELL=, or "" for COMMAND.COM */
static int cfg_depth;                       /* 0 for the first CONFIG.SYS, 1 for the one BOOT= goes to */

/* CONFIG.SYS of the boot device into cfg_buf. Returns its length, -1 when
 * there is none. */
static int cfg_read(void)
{
    char path[DOS_MAX_PATH + 16];
    int dev = dos_boot_dev;
    int state, h, c, n = 0;

    if (boot_hint_disk && cfg_depth == 0 && dos_in_bios()) {
        /* V32BIOS booted from the host disk: load its driver and carry on from DISK:, whose own
         * CONFIG.SYS and AUTOEXEC.BAT then run (and may chain on to another volume) */
        scopy(cfg_buf, "DEVICE=V32DEV.SYS\nBOOT=D:\n");
        return slen(cfg_buf);
    }
    scopy(path, dfs_devname(dev));
    sappend(path, "\\CONFIG.SYS");
    state = dfs_state[dev];
    if (dfs_locked[dev])
        dfs_state[dev] = DOS_ST_READY;   /* just this once: see above */
    h = dos_fopen(path, 0);
    if (h >= 0) {
        for (;;) {
            c = dos_fgetc(h);
            if (c < 0)
                break;
            if (n >= CFG_MAX) {
                printf("CONFIG.SYS is too long: the rest is ignored\n");
                break;
            }
            cfg_buf[n] = c & 255;
            n++;
        }
        dos_fclose(h);
    }
    dfs_state[dev] = state;
    cfg_buf[n] = '\0';
    if (h < 0)
        return -1;
    return n;
}

/* is `line` (upper case already for the first word) this keyword, followed
 * by nothing, a space, a tab or '='? Returns the index after it, or -1. */
static int cfg_keyword(char *line, char *kw)
{
    int i = 0;

    while (kw[i] != '\0') {
        if (upch(line[i]) != kw[i])
            return -1;
        i++;
    }
    if (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' &&
        line[i] != '=')
        return -1;
    return i;
}

/* A size: digits, then K (x 1024) or M (x 1048576) or nothing (words). -1 if
 * it is not a size. */
static int cfg_size(char *s, int *end)
{
    int n = 0, i = 0;

    if (s[i] < '0' || s[i] > '9')
        return -1;
    while (s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        if (n > 4194304)
            return -1;
        i++;
    }
    if (s[i] == 'K' || s[i] == 'k') {
        n *= 1024;
        i++;
    } else if (s[i] == 'M' || s[i] == 'm') {
        n *= 1048576;
        i++;
    }
    *end = i;
    return n;
}

/* The value of RAMDISK=: "size" for RAM:, or "name,size". */
static void cfg_ramdisk(char *val)
{
    char name[16];
    int i = 0, j = 0, device = DOS_DEV_RAM, size, end;

    while (val[i] == ' ' || val[i] == '\t')
        i++;
    if (!(val[i] >= '0' && val[i] <= '9')) {
        while (val[i] != '\0' && val[i] != ',' && val[i] != ' ' && j < 15) {
            name[j] = upch(val[i]);
            j++;
            i++;
        }
        name[j] = '\0';
        if (j > 0 && name[j - 1] == ':')
            name[j - 1] = '\0';
        device = dos_dev_by_name(name);
        while (val[i] == ' ')
            i++;
        if (val[i] == ',')
            i++;
        while (val[i] == ' ')
            i++;
        if (device < 0 || !dfs_is_ram(device)) {
            printf("RAMDISK= does not name a RAM disk: %s\n", name);
            return;
        }
    }
    size = cfg_size(val + i, &end);
    if (size < 0) {
        printf("RAMDISK= needs a size: %s\n", val + i);
        return;
    }
    if (size == 0 && device != DOS_DEV_RAM) {
        dos_ramdisk_remove(device);
        return;
    }
    if (dos_ramdisk_create(device, size) < 0)
        printf("RAMDISK=: %s\n", dos_errmsg());
}

/* The value of DEVICE=...: a driver and its arguments, or a device name.
 * Returns 1 when a driver was switched on, and puts a default-device
 * request into `defdev` (a device name as written, else ""). */
static int cfg_device(char *val, char *defdev)
{
    char name[DOS_LINE_MAX];
    int i = 0, j = 0, k, base;
    struct dos_driver *d;

    while (val[i] == ' ' || val[i] == '\t')
        i++;
    while (val[i] != '\0' && val[i] != ' ' && val[i] != '\t' &&
           j < DOS_LINE_MAX - 1) {
        name[j] = val[i];
        j++;
        i++;
    }
    name[j] = '\0';
    if (j == 0) {
        printf("DEVICE= needs a driver or a device name\n");
        return 0;
    }
    /* "MEM:" alone: a device name, the old DEVICE= of CONFIG.SYS */
    if (name[j - 1] == ':') {
        scopy(defdev, name);
        return 0;
    }
    /* the driver's own name: after the last \ / or : of the path */
    base = 0;
    for (k = 0; name[k] != '\0'; k++) {
        name[k] = upch(name[k]);
        if (name[k] == '\\' || name[k] == '/' || name[k] == ':')
            base = k + 1;
    }
    d = dos_driver_find(name + base);
    if (d == 0 || !d->present) {
        /* a driver that is a file: load it now (the path as written, so
         * DEVICE=M:\DRIVERS\FOO.SYS finds it where it is) */
        if (!mod_load_driver(name))
            return 0;
        d = dos_driver_find(name + base);
        if (d == 0 && mod_last_driver != 0)
            d = mod_last_driver;
        if (d == 0)
            return 0;
    }
    return dos_driver_load(d, val + i);
}

static void run_config(void);

/* BOOT=: the device named becomes the boot device and its CONFIG.SYS is run. */
static void cfg_chain(char *val)
{
    char name[16];
    int j = 0, dev;

    while (val[j] != '\0' && val[j] != ':' && val[j] != ' ' && val[j] != '\t' && j < 15) {
        name[j] = upch(val[j]);
        j++;
    }
    name[j] = '\0';
    dev = j > 0 ? dos_dev_by_name(name) : -1;
    if (dev < 0 || dfs_state[dev] != DOS_ST_READY) {
        printf("BOOT=%s: not available%s\n", val,
               dev >= 0 && dfs_is_disk(dev) ? " (is V32DEV running?)" : "");
        return;
    }
    dos_boot_dev = dev;
    dos_drive = dev;
    dos_cwd[dev][0] = '\0';
    printf("Booting from %s\n", dfs_devname(dev));
    cfg_depth++;
    run_config();
    cfg_depth--;
}

/* Read and carry out CONFIG.SYS. */
static void run_config(void)
{
    char line[DOS_LINE_MAX];
    char defdev[DOS_LINE_MAX];
    char bootdev[DOS_LINE_MAX];
    int n, p, i, k, loaded = 0;

    defdev[0] = '\0';
    bootdev[0] = '\0';
    n = cfg_read();
    if (n <= 0)
        return;
    p = 0;
    while (p < n) {
        /* one line, without its CR and LF */
        i = 0;
        while (p < n && cfg_buf[p] != '\n') {
            if (cfg_buf[p] != '\r' && i < DOS_LINE_MAX - 1) {
                line[i] = cfg_buf[p];
                i++;
            }
            p++;
        }
        p++;
        line[i] = '\0';
        i = 0;
        while (line[i] == ' ' || line[i] == '\t')
            i++;
        if (line[i] == '\0' || line[i] == ';')
            continue;
        if (cfg_keyword(line + i, "REM") >= 0)
            continue;
        k = cfg_keyword(line + i, "DEVICE");
        if (k < 0)
            k = cfg_keyword(line + i, "DEVICEHIGH");
        if (k >= 0) {
            i += k;
            while (line[i] == ' ' || line[i] == '\t')
                i++;
            if (line[i] == '=') {
                if (cfg_device(line + i + 1, defdev))
                    loaded = 1;
                continue;
            }
        }
        k = cfg_keyword(line + i, "RAMDISK");
        if (k >= 0) {
            i += k;
            while (line[i] == ' ' || line[i] == '\t')
                i++;
            if (line[i] == '=') {
                cfg_ramdisk(line + i + 1);
                continue;
            }
        }
        k = cfg_keyword(line + i, "HDDSOUND");
        if (k >= 0) {
            i += k;
            while (line[i] == ' ' || line[i] == '\t')
                i++;
            if (line[i] == '=') {
                i++;
                while (line[i] == ' ' || line[i] == '\t')
                    i++;
                if (cfg_keyword(line + i, "ON") >= 0)
                    hdd_wanted = 1;
                else if (cfg_keyword(line + i, "OFF") >= 0)
                    hdd_wanted = 0;
                else
                    printf("HDDSOUND= is ON or OFF\n");
                continue;
            }
        }
        k = cfg_keyword(line + i, "PATH");
        if (k >= 0) {
            i += k;
            while (line[i] == ' ' || line[i] == '\t')
                i++;
            if (line[i] == '=') {
                sh_cmd_path(line + i + 1);
                continue;
            }
        }
        k = cfg_keyword(line + i, "BOOT");
        if (k >= 0) {
            i += k;
            while (line[i] == ' ' || line[i] == '\t')
                i++;
            if (line[i] == '=') {
                i++;
                while (line[i] == ' ' || line[i] == '\t')
                    i++;
                if (cfg_depth > 0)
                    printf("BOOT= is ignored in the CONFIG.SYS of %s\n", dfs_devname(dos_boot_dev));
                else if (bootdev[0] == '\0')
                    scopy(bootdev, line + i);
                continue;
            }
        }
        k = cfg_keyword(line + i, "SHELL");
        if (k >= 0) {
            i += k;
            while (line[i] == ' ' || line[i] == '\t')
                i++;
            if (line[i] == '=') {
                i++;
                while (line[i] == ' ' || line[i] == '\t')
                    i++;
                scopy(dos_shell_path, line + i);
                continue;
            }
        }
        printf("Unrecognized command in CONFIG.SYS:\n  %s\n", line + i);
    }
    if (loaded) {
        dfs_driver_changed(1);
        dos_driver_show_all();
    }
    if (defdev[0] != '\0') {
        i = dos_parse_path(line, &k, defdev);
        if (i && (dfs_state[k] == DOS_ST_READY))
            dos_drive = k;
    }
    if (bootdev[0] != '\0')
        cfg_chain(bootdev);
}
