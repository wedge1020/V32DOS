/* ****************************************************************************
 *  v32dos-config.c -- CONFIG.SYS, read at every boot. Included by v32dos.c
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
 *  Anything else is reported ("Unrecognized command in CONFIG.SYS") and
 *  skipped. The file is read whole first, from the boot device even when it
 *  is a byte-addressed card that is still locked, since the driver that
 *  unlocks it is named in this very file.
 * ****************************************************************************/

static char cfg_buf[CFG_MAX + 1];
static char dos_shell_path[DOS_LINE_MAX];   /* SHELL=, or "" for COMMAND.COM */

/* CONFIG.SYS of the boot device into cfg_buf. Returns its length, -1 when
 * there is none. */
static int cfg_read(void)
{
    char path[DOS_MAX_PATH + 16];
    int dev = dos_boot_dev;
    int state, h, c, n = 0;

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

/* Read and carry out CONFIG.SYS. */
static void run_config(void)
{
    char line[DOS_LINE_MAX];
    char defdev[DOS_LINE_MAX];
    int n, p, i, k, loaded = 0;

    defdev[0] = '\0';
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
}
