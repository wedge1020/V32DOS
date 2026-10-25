/* ****************************************************************************
 *  driver.c -- the V32DOS driver table. Included by v32dos.c before fs.c.
 *
 *  A driver is a struct of function pointers (struct dos_driver, in
 *  mod/dosapi.h). The storage layer (fs.c) and CONFIG.SYS (config.c) reach
 *  a driver only through it, never by name, so a driver is something that is
 *  REGISTERED, not something fs.c knows about.
 *
 *  A driver gets into the table in one of two ways:
 *    - it is a LOADABLE MODULE, a file (BYTEADDR.SYS): DEVICE= or its
 *      command has the loader (loader.c) read it into RAM, and its main()
 *      fills in the struct and calls dos_driver_register();
 *    - V32DOS keeps a PLACEHOLDER for a driver it must know about before the
 *      file can be read (bootrd.c): enough to recognize and read a volume
 *      of that driver's format, with `present` = 0. A card can then name
 *      the driver that unlocks it in its own CONFIG.SYS. When the real
 *      driver registers under the same name it takes the placeholder's
 *      place in the table, and in every volume that was using it.
 *
 *  What a driver can be, today: a STORAGE driver. It owns one on-card format
 *  (`format`, the version word of the V32DFS header) and moves file data and
 *  the directory between that format and the one-character-per-word form the
 *  rest of V32DOS uses. BYTEADDR.SYS is the first. Fields that do not apply
 *  to a driver stay 0 / NULL and are never called.
 * ****************************************************************************/

#define DOS_MAX_DRIVERS 8

/* the placeholders built into V32DOS (bootrd.c), and the loader (loader.c) */
static void bya_register_placeholder(void);
static int mod_load_driver(char *name);
static void dfs_driver_replaced(struct dos_driver *old, struct dos_driver *d);

static struct dos_driver *dos_drivers[DOS_MAX_DRIVERS];
static int dos_driver_count = 0;
static struct dos_driver *mod_last_driver;  /* what the last loaded module registered */

/* Add a driver to the table. A driver of the same name that is only a
 * placeholder is replaced by it. 0 when the table is full. */
static int dos_driver_register(struct dos_driver *d)
{
    int i;

    for (i = 0; i < dos_driver_count; i++)
        if (streq(dos_drivers[i]->name, d->name)) {
            if (dos_drivers[i]->present)
                return 0;               /* it is here already */
            d->present = 1;
            dfs_driver_replaced(dos_drivers[i], d);
            dos_drivers[i] = d;
            return 1;
        }
    if (dos_driver_count >= DOS_MAX_DRIVERS)
        return 0;
    d->present = 1;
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
            dos_drivers[i]->layer_read == 0 && dos_drivers[i]->serves(device))
            return dos_drivers[i];
    return 0;
}

/* Switch a driver on (DEVICE= line or its command). A placeholder is first
 * made real: its file is loaded (loader.c). 1 when it is on. */
static int dos_driver_load(struct dos_driver *d, char *args)
{
    char name[32];

    if (!d->present) {
        scopy(name, d->name);
        if (!mod_load_driver(name))
            return 0;
        d = dos_driver_find(name);
        if (d == 0 || !d->present)
            return 0;
    }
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

/* Before each prompt: the drivers that watch something (a host disk swapped) look. */
static void dos_driver_poll_all(void)
{
    int i;

    for (i = 0; i < dos_driver_count; i++)
        if (dos_drivers[i]->loaded && dos_drivers[i]->present && dos_drivers[i]->poll != 0)
            dos_drivers[i]->poll();
}

/* Say which drivers are loaded (boot, after CONFIG.SYS) */
static void dos_driver_show_all(void)
{
    int i;

    for (i = 0; i < dos_driver_count; i++)
        if (dos_drivers[i]->loaded && dos_drivers[i]->show != 0)
            dos_drivers[i]->show();
}

/* Boot: put the placeholders in the table. The drivers themselves are
 * files: a DEVICE= line (or a driver's command) loads them. */
static void drv_register_all(void)
{
    dos_driver_count = 0;
    bya_register_placeholder();
}
