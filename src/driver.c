/* ****************************************************************************
 *  driver.c -- the V32DOS driver table. Included by v32dos.c before fs.c.
 *
 *  A driver is a struct of function pointers. The storage layer (fs.c) and
 *  CONFIG.SYS (config.c) reach a driver only through it, never by name, so
 *  a driver is something that is REGISTERED, not something fs.c knows about.
 *  At present every driver is built into the cartridge and registers itself
 *  at boot (drv_register_all, below); a driver that arrives at run time
 *  fills in the same struct and calls dos_driver_register() too.
 *
 *  What a driver can be, today: a STORAGE driver. It owns one on-card format
 *  (`format`, the version word of the V32DFS header) and moves file data and
 *  the directory between that format and the one-character-per-word form the
 *  rest of V32DOS uses. BYTEADDR.SYS is the first. Fields that do not apply
 *  to a driver stay 0 / NULL and are never called.
 * ****************************************************************************/

#define DOS_MAX_DRIVERS 8

struct dos_driver {
    char *name;         /* its file name, as on a DEVICE= line: "BYTEADDR.SYS" */
    char *command;      /* the prompt command that talks to it, "" for none */
    char *unit;         /* what a unit of the volume is called, for messages */
    int   format;       /* the V32DFS version word it reads and writes */
    int   per_word;     /* units in a word of the device */
    int   data_start;   /* first unit of the data area */
    int   loaded;       /* DEVICE= or its command switched it on */

    /* DEVICE=name args: switch it on. 1 if done, 0 if the arguments were bad */
    int  (*load)(char *args);
    /* is it serving this device (MEM:, RAM:) now? */
    int  (*serves)(int device);
    /* file data: n units from unit `off` of the device, one per word of dst */
    void (*read)(int device, int *dst, int off, int n);
    void (*write)(int device, int *src, int off, int n);
    /* the whole directory <-> dfs_dir[device] */
    void (*read_dir)(int device);
    void (*write_dir)(int device);
    /* "is loaded for ..." line, for boot and for the command */
    void (*show)(void);
    /* the command `command`, given what follows it on the line */
    void (*run)(char *tail);
};

/* the drivers built into the cartridge; each registers itself */
static void bya_register(void);         /* byteaddr.c */

static struct dos_driver *dos_drivers[DOS_MAX_DRIVERS];
static int dos_driver_count = 0;

/* Add a driver to the table. 0 when the table is full. */
static int dos_driver_register(struct dos_driver *d)
{
    if (dos_driver_count >= DOS_MAX_DRIVERS)
        return 0;
    dos_drivers[dos_driver_count] = d;
    dos_driver_count++;
    return 1;
}

/* The driver a DEVICE= line names. `name` may carry a path (C:\FOO.SYS) and
 * may leave out the .SYS; case does not matter. NULL when there is none. */
static struct dos_driver *dos_driver_find(char *name)
{
    char want[DOS_LINE_MAX];
    char have[DOS_LINE_MAX];
    int i, k, base = 0, n;

    for (k = 0; name[k] != '\0' && k < DOS_LINE_MAX - 1; k++) {
        want[k] = upch(name[k]);
        if (want[k] == '\\' || want[k] == '/' || want[k] == ':')
            base = k + 1;
    }
    want[k] = '\0';
    for (i = 0; i < dos_driver_count; i++) {
        scopy(have, dos_drivers[i]->name);
        if (streq(want + base, have))
            return dos_drivers[i];
        n = slen(have);                 /* ...or without the ".SYS" */
        if (n > 4 && streq(have + n - 4, ".SYS")) {
            have[n - 4] = '\0';
            if (streq(want + base, have))
                return dos_drivers[i];
        }
    }
    return 0;
}

/* The driver that reads and writes this on-card format, or NULL */
static struct dos_driver *dos_driver_for_format(int format)
{
    int i;

    for (i = 0; i < dos_driver_count; i++)
        if (dos_drivers[i]->format == format)
            return dos_drivers[i];
    return 0;
}

/* The loaded driver that is serving this device, or NULL: the one that
 * makes new volumes on it */
static struct dos_driver *dos_driver_serving(int device)
{
    int i;

    for (i = 0; i < dos_driver_count; i++)
        if (dos_drivers[i]->loaded && dos_drivers[i]->serves != 0 &&
            dos_drivers[i]->serves(device))
            return dos_drivers[i];
    return 0;
}

/* Switch a driver on (DEVICE= line or its command). 1 when it is on. */
static int dos_driver_load(struct dos_driver *d, char *args)
{
    if (d->load != 0 && !d->load(args))
        return 0;
    d->loaded = 1;
    return 1;
}

/* Run a prompt command that belongs to a driver. 1 when `cmd` was one. */
static int dos_driver_command(char *cmd, char *tail)
{
    int i;

    for (i = 0; i < dos_driver_count; i++)
        if (dos_drivers[i]->command[0] != '\0' &&
            dos_drivers[i]->run != 0 &&
            streq(cmd, dos_drivers[i]->command)) {
            dos_drivers[i]->run(tail);
            return 1;
        }
    return 0;
}

/* Say which drivers are loaded (boot, after CONFIG.SYS) */
static void dos_driver_show_all(void)
{
    int i;

    for (i = 0; i < dos_driver_count; i++)
        if (dos_drivers[i]->loaded && dos_drivers[i]->show != 0)
            dos_drivers[i]->show();
}

/* Boot: put every driver built into the cartridge in the table. They are
 * registered, not loaded: a DEVICE= line (or a driver's command) loads them. */
static void drv_register_all(void)
{
    dos_driver_count = 0;
    bya_register();
}
