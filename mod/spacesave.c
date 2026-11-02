/* ****************************************************************************
 *  spacesave.c -- SPACESAVE.SYS, compressed volumes for V32DOS: a LOADABLE
 *  DRIVER MODULE (a "layer" driver, struct dos_driver version 7), built into
 *  C:\SPACESAVE.SYS and loaded by DEVICE=SPACESAVE.SYS in CONFIG.SYS or by the
 *  SPACESAVE command.
 *
 *  A compressed volume is a memory card partition (or, version 15, a volume of a
 *  host disk) whose header says "format 5". Inside it V32DOS finds a whole V32DFS volume (word- or byte-addressed,
 *  as FORMAT /W and /B choose) of several times the card words, because every
 *  256 words of it are stored compressed, in a block map and clusters (see
 *  ss_core.h for the layout). Make one with
 *
 *       FORMAT MEM2: /S        compressed 3:1 (the volume inside is 3 times the card words)
 *       FORMAT MEM2: /S4 /B    4:1, byte-addressed inside
 *
 *  The volume the system boots from cannot be compressed: CONFIG.SYS has to be
 *  read before any driver is loaded. Without the driver a compressed volume is
 *  "locked", like a byte-addressed one without BYTEADDR.SYS.
 *
 *  FREE and DIR show the logical space; what the card really has room for is the
 *  smaller of that and an estimate from the compression got so far, so a
 *  volume that holds data which does not compress runs out early, and a file
 *  that does not fit is refused when it is closed. The command SPACESAVE shows
 *  how each volume is doing.
 * ****************************************************************************/

#include "dosmod.h"

/* the four functions ss_core.h calls and this file defines (below): declared first, since
 * ISO C (and v32cc) does not take a call to a static function that is only defined later */
struct ss_vol;
static void ss_pread(struct ss_vol *v, int *dst, int off, int n);
static void ss_pwrite(struct ss_vol *v, int *src, int off, int n);
static int *ss_alloc(int words);
static void ss_release(int *p);

#define SS_TICK() do { if (ss_ticks++ % 4 == 0) { os->putc('.'); os->flush(); } } while (0)
static int ss_ticks;
#include "ss_core.h"

static struct dos_driver ss_driver;
static struct ss_vol ss_vols[DOS_DEVICES];

static void ss_pread(struct ss_vol *v, int *dst, int off, int n)
{
    os->media_read(v->dev, dst, off, n);
}

static void ss_pwrite(struct ss_vol *v, int *src, int off, int n)
{
    os->media_write(v->dev, src, off, n);
}

static int *ss_alloc(int words)
{
    return (int *)os->malloc(words);
}

static void ss_release(int *p)
{
    os->free(p);
}

/* ---- the driver's side ------------------------------------------------------------ */

static int ss_serves(int device)
{
    return ss_driver.loaded && os->part_span(device) > 0;
}

static int ss_load(char *args)
{
    int i = 0;

    while (args[i] == ' ' || args[i] == '\t')
        i++;
    if (args[i] != '\0') {
        os->puts("SPACESAVE.SYS: invalid switch: ");
        os->puts(args);
        os->putc('\n');
        return 0;
    }
    return 1;
}

static int ss_layer_open(int device)
{
    struct ss_vol *v = &ss_vols[device];

    if (v->attached)
        ss_close(v);
    v->dev = device;
    if (!ss_open(v, os->part_span(device)))
        return 0;
    return ss_lwords(v);
}

static void ss_layer_close(int device)
{
    ss_close(&ss_vols[device]);
}

static int ss_layer_make(int device, int ratio)
{
    struct ss_vol *v = &ss_vols[device];

    if (v->attached)
        ss_close(v);
    v->dev = device;
    return ss_make(v, os->part_span(device), ratio);
}

static void ss_layer_read(int device, int *dst, int off, int n)
{
    ss_read(&ss_vols[device], dst, off, n);
}

static int ss_layer_write(int device, int *src, int off, int n)
{
    return ss_write(&ss_vols[device], src, off, n);
}

static int ss_layer_sync(int device)
{
    return ss_sync(&ss_vols[device]);
}

/* before each prompt: nothing a command wrote stays unstored */
static void ss_poll(void)
{
    int d;

    for (d = 0; d < DOS_DEVICES; d++)
        if (ss_vols[d].attached)
            ss_sync(&ss_vols[d]);
}

static int ss_layer_free(int device)
{
    return ss_free_estimate(&ss_vols[device]);
}

/* one line for every compressed volume that is open */
static void ss_list(void)
{
    char a[24];
    char b[24];
    struct ss_vol *v;
    int d, any = 0, pct;

    for (d = 0; d < DOS_DEVICES; d++) {
        v = &ss_vols[d];
        if (!v->attached)
            continue;
        any = 1;
        ss_sync(v);        /* what is cached counts: the figures do not depend on when the shell last polled */
        os->comma_num(v->span, a);
        os->comma_num(ss_lwords(v), b);
        pct = v->ncl > 0 ? v->used_cl * 100 / v->ncl : 0;
        os->puts("  ");
        os->puts(dfs_devname(d));
        os->puts(" ");
        os->puts(a);
        os->puts(" holds ");
        os->puts(b);
        os->puts(" (");
        os->putd(v->ratio);
        os->puts(":1), ");
        os->putd(pct);
        os->puts("% full");
        if (v->nz > 0 && v->used_cl > 0) {
            os->puts(", now ");
            os->putd(v->nz * SS_B * 10 / (v->used_cl * SS_C) / 10);
            os->putc('.');
            os->putd(v->nz * SS_B * 10 / (v->used_cl * SS_C) % 10);
            os->puts(":1");
        }
        os->putc('\n');
    }
    if (!any)
        os->puts("  no compressed volumes\n");
}

static void ss_show(void)
{
    if (!ss_driver.loaded) {
        os->puts("SPACESAVE.SYS is not loaded.\n");
        return;
    }
    os->puts("SPACESAVE.SYS is loaded for the memory card.\n");
    ss_list();
}

/* The SPACESAVE command: show the driver and its volumes, or SPACESAVE ON to
 * switch the driver on, as CONFIG.SYS would. */
static void ss_run(char *tail)
{
    char word[12];
    int i = 0, j = 0;

    while (tail[i] == ' ' || tail[i] == '\t')
        i++;
    while (tail[i] != '\0' && tail[i] != ' ' && tail[i] != '\t' && j < 11) {
        word[j] = upch(tail[i]);
        j++;
        i++;
    }
    word[j] = '\0';
    if (j > 0) {
        if (!streq(word, "ON")) {
            os->puts("Usage: SPACESAVE [ON]\n");
            return;
        }
        if (!dos_driver_load(&ss_driver, tail + i))
            return;
        dfs_driver_changed(0);
    }
    ss_show();
}

void main(void)
{
    ss_driver.name = "SPACESAVE.SYS";
    ss_driver.command = "SPACESAVE";
    ss_driver.unit = "word";
    ss_driver.format = DFS_VERSION_SPACE;
    ss_driver.per_word = 1;
    ss_driver.data_start = DFS_DATA_START;
    ss_driver.loaded = 0;
    ss_driver.load = ss_load;
    ss_driver.serves = ss_serves;
    ss_driver.show = ss_show;
    ss_driver.run = ss_run;
    ss_driver.layer_open = ss_layer_open;
    ss_driver.layer_close = ss_layer_close;
    ss_driver.layer_make = ss_layer_make;
    ss_driver.layer_read = ss_layer_read;
    ss_driver.layer_write = ss_layer_write;
    ss_driver.layer_free = ss_layer_free;
    ss_driver.layer_sync = ss_layer_sync;
    ss_driver.poll = ss_poll;
    dos_driver_register(&ss_driver);
}
