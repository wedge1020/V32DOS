/* ****************************************************************************
 *  setup.c -- SETUP: install V32DOS on the memory card, as a loadable PROGRAM
 *  (C:\DOS\SETUP.COM). Needs API version 9 (the colours and the exit status;
 *  8 gave it partition, format, device_line).
 *
 *    SETUP        run the installer (a card that already has V32DOS offers to
 *                 repair it instead of erasing it)
 *    SETUP /P     first ask "Run SETUP now?" (the AUTOEXEC.BAT of the install
 *                 disks, so that every boot without a prepared card offers it)
 *    SETUP /D     the defaults, no questions: one volume the size of the card,
 *                 word addressing (if the commands do not fit, a small MEM: and a
 *                 byte-addressed MEM2:), the commands copied. On a card that already
 *                 has V32DOS it repairs instead (add /F to erase it anyway).
 *    SETUP /R     repair, no questions: the card is NOT erased. CONFIG.SYS gets
 *                 the DEVICE= lines the volumes need, AUTOEXEC.BAT is written
 *                 if it is missing, the commands and drivers are copied again.
 *    SETUP /R dev repair that volume instead (also /R:dev): any volume that is ready and can be written -- MEM:, MEM2:,
 *                 DISK: .. DISK8:, RAM: .. RAM7:; no memory card is needed for the ones that are not on it.
 *    SETUP /T:DISK2:  install on that volume (prepared already: FDISK, FORMAT; any device, as /R dev): the commands go
 *                 to its \DOS, with the CONFIG.SYS (DEVICE= lines for the drivers and the volume),
 *                 AUTOEXEC.BAT (PATH) and COMMAND.COM and drivers in the root of the volume that boots (a host disk
 *                 volume: DISK:; a RAM disk: itself; a card volume: MEM:). Nothing is partitioned.
 *    SETUP /S:D:  install from that device: the commands are the \DOS\*.COM of
 *                 D: (a host disk, a RAM disk, another card volume) and its
 *                 COMMAND.COM, BYTEADDR.SYS and SPACESAVE.SYS. Without /S the
 *                 source is B: (V32BIOS's ROM disk) when there is one, else C:.
 *
 *  Interactively it asks how many volumes the card gets (1 to 8), the size of
 *  each, whether each is word- or byte-addressed and whether it is compressed
 *  (SPACESAVE; not the first volume, which is the one that boots), whether the
 *  big commands BASIC, ZM and ASM go on the volume that holds them (each one that fits,
 *  asked about one at a time),
 *  and which volume that is: MEM:, or a later one, in which case MEM: only
 *  boots (CONFIG.SYS names the volume: DEVICE=MEM2:; AUTOEXEC.BAT sets PATH).
 *  It partitions and formats the card, writes CONFIG.SYS and AUTOEXEC.BAT on
 *  MEM: with the DEVICE= lines the choices need, and copies the commands to
 *  \DOS of that volume.
 *
 *  The screen is white-on-blue's cousin: yellow text on a blue background,
 *  put back as it was when SETUP ends. The exit status (IF ERRORLEVEL in a
 *  batch file) is 0 when something was installed or repaired, 1 otherwise.
 * ****************************************************************************/

#include "dosmod.h"

#define BLUE   DOS_RGB(0, 0, 170)
#define TEXT   DOS_INK(3)               /* yellow */

static int src;                        /* the install source: B: (the BIOS ROM disk), C:, or what /S: says */
static char srcname[DOS_LINE_MAX];     /* /S:name -- the device named, "" for none */
static int old_paper = -1;             /* the paper before SETUP; -1: not changed */
static int unatt = 0;                  /* /D or /R: no questions, no waiting at the end */
static int tgt = DOS_DEV_MEM;               /* where the commands go: MEM:, or a volume behind a small boot MEM: */
static int bootv = DOS_DEV_MEM;             /* the volume that boots (CONFIG.SYS, AUTOEXEC.BAT, COMMAND.COM): MEM:, or DISK: for /T: */
static char tname[DOS_LINE_MAX];            /* /T:name -- install on that host disk volume, "" for the memory card */
static char endmsg[100], endmsg2[100];      /* what ends an installation on another volume (install_disk) */
static int diskmode = 0;                    /* an installation on a host disk (/T:) */
static int vmode = 0;                  /* a volume was reformatted (not an installation) */
static int done = 0;                   /* something was installed or repaired */
static char cfg[700];                  /* CONFIG.SYS being written */
static char old[700];                  /* the CONFIG.SYS being replaced */
static char numbuf[24];
static char pathbuf[DOS_MAX_PATH + 16];
static char pathbuf2[DOS_MAX_PATH + 16];
static char namebuf[DOS_MAX_PATH];
static int col;                        /* where the file list is on its line */

static int vol_dev(int i)
{
    return DOS_VOL_DEV(i);
}

/* ---- the look ------------------------------------------------------------ */

static void title(void)
{
    os->term_fill(0, 0, 1, DOS_COLS, ' ' | DOS_ATTR_REVERSE | TEXT);
    os->term_text(0, 2, "V32DOS SETUP", DOS_ATTR_REVERSE | TEXT);
    os->term_text(0, DOS_COLS - 14, "ESC cancels", DOS_ATTR_REVERSE | TEXT);
}

static void look_on(void)
{
    old_paper = os->term_paper(BLUE);
    os->cls();
    os->term_attr(TEXT);
    title();
    os->term_goto(2, 0);
}

static void look_off(int clear)
{
    if (old_paper != -1) {
        os->term_attr(0);
        os->term_paper(old_paper);
        old_paper = -1;
        if (clear)
            os->cls();
    }
}

/* ---- asking -------------------------------------------------------------- */

static int ask_yn(char *question, int dflt)
{
    int c;

    os->puts(question);
    os->puts(dflt ? " (Y/N, ENTER = Y)? " : " (Y/N, ENTER = N)? ");
    os->flush();
    for (;;) {
        c = os->getkey();
        if (c == 'y' || c == 'Y' || c == 'n' || c == 'N' || c == 27 || c == 13 || c == 10)
            break;
    }
    if (c == 13 || c == 10)
        c = dflt ? 'y' : 'n';
    if (c == 'y' || c == 'Y') {
        os->puts("Y\n");
        return 1;
    }
    os->puts("N\n");
    return 0;
}

/* "64K", "2M", "20000": words; 0 for an empty line; -1 for rubbish */
static int parse_size(char *s)
{
    int n = 0, i = 0, any = 0;

    while (s[i] == ' ')
        i++;
    while (s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        any = 1;
        i++;
    }
    if (!any)
        return s[i] == '\0' ? 0 : -1;
    if (s[i] == 'k' || s[i] == 'K') {
        n = n * 1024;
        i++;
    } else if (s[i] == 'm' || s[i] == 'M') {
        n = n * 1048576;
        i++;
    }
    while (s[i] == ' ')
        i++;
    return s[i] == '\0' ? n : -1;
}

static void put_num(int n)
{
    os->comma_num(n, numbuf);
    os->puts(numbuf);
}

/* ---- files --------------------------------------------------------------- */

static void put_str(int h, char *s)
{
    int i = 0;

    while (s[i] != '\0') {
        os->fputc(h, s[i]);
        i++;
    }
}

static int write_text(char *name, char *text)
{
    int h = os->fopen(name, 1);

    if (h < 0) {
        os->print_error();
        return 0;
    }
    put_str(h, text);
    os->fclose(h);
    return 1;
}

/* the big commands, one bit each: 1 ZM, 2 ASM, 4 BASIC (0: not a big one) */
#define BIG_ZM    1
#define BIG_ASM   2
#define BIG_BASIC 4
#define BIG_ALL   7

static int big_bit(char *name)
{
    if (streq(name, "ZM.COM"))
        return BIG_ZM;
    if (streq(name, "ASM.COM"))
        return BIG_ASM;
    if (streq(name, "BASIC.COM"))
        return BIG_BASIC;
    return 0;
}

/* is this entry of the install disk a command to copy: \DOS\NAME.COM, leaving out SETUP itself.
 * A big command is wanted when its bit is in `mask`; the others when `only` is 0
 * (only = 1 asks for just the big commands of `mask`, to size them). */
static int wanted(char *path, int mask, int only)
{
    int n = slen(path), b;

    if (n < 9 || path[0] != '\\' || upch(path[1]) != 'D' || upch(path[2]) != 'O' ||
        upch(path[3]) != 'S' || path[4] != '\\')
        return 0;
    if (!streq(path + n - 4, ".COM"))
        return 0;
    os->path_last(path, namebuf);
    if (streq(namebuf, "SETUP.COM"))
        return 0;
    b = big_bit(namebuf);
    if (b)
        return (mask & b) != 0;
    return !only;
}

/* which big commands the install disk has */
static int source_big(void)
{
    int i, m = 0;

    for (i = 0; i < DFS_ENTRIES; i++)
        if (dfs_dir[src][i].path[0] != '\0' && wanted(dfs_dir[src][i].path, BIG_ALL, 1))
            m |= big_bit(namebuf);
    return m;
}

/* the files of the install disk's root that go to the root of MEM: */
static int root_wanted(int k)
{
    char *name = k == 0 ? "COMMAND.COM" : (k == 1 ? "BYTEADDR.SYS" : "SPACESAVE.SYS");

    scopy(pathbuf, dfs_devname(src));
    sappend(pathbuf, "\\");
    sappend(pathbuf, name);
    return os->exists(pathbuf);
}

static int root_size(int k)
{
    int dev, idx;

    if (!root_wanted(k))
        return 0;
    if (!os->parse_path(pathbuf2, &dev, pathbuf))
        return 0;
    idx = os->find(dev, pathbuf2);
    return idx >= 0 ? dfs_dir[dev][idx].size : 0;
}

/* what `words` characters of a file take on a volume, in that volume's own unit (a word on a
 * word-addressed volume, a byte on a byte-addressed one: a character is one unit either way, the
 * byte-addressed volume just has four times as many units to the word; every file also has some
 * rounding). It used to divide by four for a byte volume, which stated the need in card words
 * under a "bytes" label and made an install that did not fit look as if it would. */
static int units(int words, int count, int mode1)
{
    return mode1 ? words + 3 * count : words;
}

/* total size and number of the files wanted() accepts, plus the root files when `root` */
static int set_size(int mask, int only, int mode1, int root, int *count)
{
    int i, n = 0, c = 0;

    for (i = 0; i < DFS_ENTRIES; i++)
        if (dfs_dir[src][i].path[0] != '\0' && wanted(dfs_dir[src][i].path, mask, only)) {
            n += dfs_dir[src][i].size;
            c++;
        }
    if (root)
        for (i = 0; i < 3; i++)
            if (root_wanted(i)) {
                n += root_size(i);
                c++;
            }
    *count = c;
    return units(n, c, mode1);
}

/* is `to` already a copy of `from` (the same characters)? */
static int same_file(char *from, char *to)
{
    int h1, h2, c1, c2, same = 1;

    h1 = os->fopen(from, 0);
    if (h1 < 0)
        return 0;
    h2 = os->fopen(to, 0);
    if (h2 < 0) {
        os->fclose(h1);
        return 0;
    }
    for (;;) {
        c1 = os->fgetc(h1);
        c2 = os->fgetc(h2);
        if (c1 != c2) {
            same = 0;
            break;
        }
        if (c1 < 0)
            break;
    }
    os->fclose(h1);
    os->fclose(h2);
    return same;
}

static int skipped;                    /* files left alone because they were already there */

/* 1 when `to` is a copy of `from` (written now), 2 when it already was, 0 when it failed (the
 * partial file is removed and print_error says why) */
static int copy_one(char *from, char *to)
{
    int h1, h2, c;

    if (os->exists(to) && same_file(from, to)) {
        skipped++;
        return 2;
    }
    h1 = os->fopen(from, 0);
    if (h1 < 0)
        return 0;
    h2 = os->fopen(to, 1);
    if (h2 < 0) {
        os->fclose(h1);
        return 0;
    }
    for (;;) {
        c = os->fgetc(h1);
        if (c < 0)
            break;
        os->fputc(h2, c);
    }
    os->fclose(h1);
    if (os->fclose(h2) < 0) {          /* the card is full: nothing was written */
        os->putc('\n');
        os->print_error();
        os->delete(to);
        return 0;
    }
    return 1;
}

/* a name in a wrapped list */
static void list_name(char *name)
{
    int n = slen(name);

    if (col + n + 1 > DOS_COLS - 2) {
        os->putc('\n');
        col = 0;
    }
    os->puts(name);
    os->putc(' ');
    col += n + 1;
}

/* copy the wanted commands (with the big ones in `mask`) and the root files to MEM:. 1 if all went */
static int copy_commands(int mask)
{
    char name[DOS_MAX_PATH];
    char from[DOS_MAX_PATH + 16];
    char to[DOS_MAX_PATH + 16];
    int i, n;
    char *rn;

    scopy(to, dfs_devname(tgt));
    sappend(to, "\\DOS");
    os->mkdir(to);
    col = 0;
    skipped = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[src][i].path[0] == '\0' || !wanted(dfs_dir[src][i].path, mask, 0))
            continue;
        os->path_last(dfs_dir[src][i].path, name);
        scopy(from, dfs_devname(src));
        sappend(from, dfs_dir[src][i].path);
        scopy(to, dfs_devname(tgt));
        sappend(to, "\\DOS\\");
        sappend(to, name);
        os->flush();
        n = copy_one(from, to);
        if (n == 0) {
            os->puts("  failed: ");
            os->puts(name);
            os->putc('\n');
            return 0;
        }
        if (n == 1)
            list_name(name);
    }
    /* the interpreter and the drivers, in the root (a byte-addressed boot volume reads the
     * driver from where it is installed) */
    for (i = 0; i < 3; i++) {
        if (bootv == DOS_DEV_MEM && tgt != DOS_DEV_MEM)
            continue;               /* behind a boot MEM:, C: has them */
        if (!root_wanted(i))
            continue;
        rn = i == 0 ? "COMMAND.COM" : (i == 1 ? "BYTEADDR.SYS" : "SPACESAVE.SYS");
        scopy(from, dfs_devname(src));
        sappend(from, "\\");
        sappend(from, rn);
        scopy(to, dfs_devname(bootv));
        sappend(to, "\\");
        sappend(to, rn);
        n = copy_one(from, to);
        if (n == 0) {
            os->puts("  failed: ");
            os->puts(rn);
            os->putc('\n');
            return 0;
        }
        if (n == 1)
            list_name(rn);
    }
    if (col > 0)
        os->putc('\n');
    if (skipped > 0) {
        os->putd(skipped);
        os->puts(" files were already there and are left alone.\n");
    }
    return 1;
}

/* the space the commands already on MEM: take (a repair writes them over) */
static int reclaimable(void)
{
    int i, n = 0, len;
    struct dfs_entry *d = dfs_dir[tgt];

    for (i = 0; i < DFS_ENTRIES; i++) {
        if (d[i].path[0] == '\0' || d[i].size < 0)
            continue;
        len = slen(d[i].path);
        if (d[i].path[0] == '\\' && upch(d[i].path[1]) == 'D' && upch(d[i].path[2]) == 'O' &&
            upch(d[i].path[3]) == 'S' && d[i].path[4] == '\\' && len > 4)
            n += d[i].size;
        else if (d[i].path[0] == '\\' && (streq(d[i].path, "\\COMMAND.COM") ||
                 streq(d[i].path, "\\BYTEADDR.SYS") || streq(d[i].path, "\\SPACESAVE.SYS")))
            n += d[i].size;
    }
    return n;
}

/* The big commands in the order they are offered (and, unattended, filled in): BASIC, which is the
 * one most worth having on the card, then ZM, then ASM. */
static int big_order[3] = { BIG_BASIC, BIG_ZM, BIG_ASM };

static char *big_name(int bit)
{
    return bit == BIG_BASIC ? "BASIC" : (bit == BIG_ZM ? "ZM (Z-machine games)" : "ASM (assembler)");
}

/* Say what will be copied and copy it. `have` is the room on the target volume (units). Each big
 * command (BASIC, ZM, ASM) is looked at on its own and goes in when it fits in what the commands
 * leave: `ask_big` asks about each one, else those in `keep_big` stay and the others are left out
 * (a repair), and an unattended install takes every one that fits. 1 when the commands are in. */
static int install_commands(int have, int ask_big, int keep_big, int unattended)
{
    int core, ccount, bigsz, bcount, left, i, bit, sz, c, mask = 0, present;
    int mode1 = dfs_unit(tgt)[0] == 'b';
    char *tn = dfs_devname(tgt);

    present = source_big();
    core = set_size(0, 0, mode1, tgt == bootv, &ccount);
    bigsz = set_size(BIG_ALL, 1, mode1, 0, &bcount);
    os->puts("\nCommands to copy to ");
    os->puts(tn);
    os->puts("\\DOS: ");
    os->putd(ccount);
    os->puts(" files, ");
    put_num(core);
    os->putc(' ');
    os->puts(dfs_unit(tgt));
    os->puts("s.\n");
    if (bcount > 0) {
        os->puts("Optional, each one on its own: ");
        os->putd(bcount);
        os->puts(" files, ");
        put_num(bigsz);
        os->putc(' ');
        os->puts(dfs_unit(tgt));
        os->puts("s in all.\n");
    }
    os->puts(tn);
    os->puts(" has ");
    put_num(have);
    os->putc(' ');
    os->puts(dfs_unit(tgt));
    os->puts("s to use.\n");
    if (core + 64 >= have) {
        os->puts("There is no room on ");
        os->puts(tn);
        os->puts(" for the commands; use a larger volume.\n");
        return 0;
    }
    left = have - core - 64;
    for (i = 0; i < 3; i++) {
        bit = big_order[i];
        if (!(present & bit))
            continue;
        sz = set_size(bit, 1, mode1, 0, &c);
        if (sz >= left) {
            os->puts(big_name(bit));
            os->puts(" needs ");
            put_num(sz);
            os->puts(" and does not fit; it is left out.\n");
            continue;
        }
        if (ask_big) {
            os->puts(big_name(bit));
            os->puts(": ");
            put_num(sz);
            os->putc(' ');
            os->puts(dfs_unit(tgt));
            os->puts("s.\n");
            if (!ask_yn("Install it", 1))
                continue;
        } else if (!unattended && !(keep_big & bit)) {
            continue;
        }
        mask |= bit;
        left -= sz;
    }
    if (!unattended && !ask_yn("Copy the commands", 1))
        return 0;
    os->putc('\n');
    return copy_commands(mask);
}

/* ---- CONFIG.SYS and AUTOEXEC.BAT ---------------------------------------------- */

/* does text hold `word` (upper case) anywhere, ignoring case */
static int has_word(char *text, char *word)
{
    int i, j;

    for (i = 0; text[i] != '\0'; i++) {
        for (j = 0; word[j] != '\0' && text[i + j] != '\0' && upch(text[i + j]) == word[j]; j++)
            ;
        if (word[j] == '\0')
            return 1;
    }
    return 0;
}

/* the file as text into buf (at most max - 1 characters); 0 if it is not there */
static int read_text(char *name, char *buf, int max)
{
    int h, c, n = 0;

    if (!os->exists(name))
        return 0;
    h = os->fopen(name, 0);
    if (h < 0)
        return 0;
    for (;;) {
        c = os->fgetc(h);
        if (c < 0 || n >= max - 1)
            break;
        c &= 255;
        if (c != 13) {
            buf[n] = c;
            n++;
        }
    }
    buf[n] = '\0';
    os->fclose(h);
    return 1;
}

/* CONFIG.SYS for the drivers the volumes need, keeping the other lines of the old file (`old`,
 * empty when there is none): RAMDISK=, SHELL=, REM, a DEVICE=MEM: of your own... */
static int write_config(int anybyte, int anyspace, int keep)
{
    char line[DOS_LINE_MAX];
    int i = 0, j, hasdev = 0;

    scopy(cfg, "REM V32DOS configuration, written by SETUP.\n");
    if (anybyte)
        sappend(cfg, "DEVICE=BYTEADDR.SYS\n");
    if (anyspace)
        sappend(cfg, "DEVICE=SPACESAVE.SYS\n");
    while (keep && old[i] != '\0') {
        j = 0;
        while (old[i] != '\0' && old[i] != '\n') {
            if (j < DOS_LINE_MAX - 2) {
                line[j] = old[i];
                j++;
            }
            i++;
        }
        if (old[i] == '\n')
            i++;
        line[j] = '\0';
        if (j == 0 || has_word(line, "V32DOS CONFIGURATION, WRITTEN BY SETUP") ||
            has_word(line, "BYTEADDR") || has_word(line, "SPACESAVE"))
            continue;
        if (has_word(line, "DEVICE=") && line[j - 1] == ':')
            hasdev = 1;
        if (slen(cfg) + j + 2 < 700) {
            sappend(cfg, line);
            sappend(cfg, "\n");
        }
    }
    if (!hasdev) {                      /* the default device: where the commands are */
        sappend(cfg, "DEVICE=");
        sappend(cfg, dfs_devname(tgt));
        sappend(cfg, "\n");
    }
    scopy(pathbuf, dfs_devname(bootv));
    sappend(pathbuf, "\\CONFIG.SYS");
    return write_text(pathbuf, cfg);
}

static int write_autoexec(void)
{
    char text[200];

    text[0] = '\0';
    if (tgt != bootv) {                 /* the boot volume only boots: the commands are on the other volume */
        scopy(text, "PATH ");
        sappend(text, dfs_devname(tgt));
        sappend(text, "\\DOS;C:\\DOS\n");
    }
    sappend(text, "ECHO Welcome to V32DOS.\nECHO Type HELP for the commands, MEM or FDISK to look around.\nDATE\nTIME\n");
    scopy(pathbuf, dfs_devname(bootv));
    sappend(pathbuf, "\\AUTOEXEC.BAT");
    return write_text(pathbuf, text);
}

/* which volume does this CONFIG.SYS (text) say the commands are on: its DEVICE=MEM2: line; MEM: when
 * there is none (or it names something that is not a volume of the card) */
static int find_target(char *text)
{
    char name[12];
    char *key = "DEVICE=";
    int i, j, k, d;

    for (i = 0; text[i] != '\0'; i++) {
        if (i > 0 && text[i - 1] != '\n')
            continue;
        for (k = 0; key[k] != '\0' && upch(text[i + k]) == key[k]; k++)
            ;
        if (key[k] != '\0')
            continue;
        j = i + k;
        while (text[j] == ' ')
            j++;
        d = 0;
        while (text[j] != '\0' && text[j] != ':' && text[j] != '\n' && text[j] != ' ' && d < 10) {
            name[d] = upch(text[j]);
            d++;
            j++;
        }
        name[d] = '\0';
        if (text[j] != ':')
            continue;
        d = dos_dev_by_name(name);
        if (DOS_DEV_IS_CARD(d) && d != DOS_DEV_MEM)
            return os->part_span(d) > 0 ? d : DOS_DEV_MEM;
    }
    return DOS_DEV_MEM;
}

/* ---- repair ------------------------------------------------------------------ */

/* Which drivers do the card's volumes need? Looks at each volume's header (word 21 is the
 * format: 2 byte-addressed, 5 compressed). A compressed volume gets both drivers: what is
 * inside it cannot be seen without SPACESAVE. */
static void card_needs(int *anybyte, int *anyspace, int *byte0)
{
    int i, dev, v;

    *anybyte = 0;
    *anyspace = 0;
    *byte0 = 0;
    for (i = 0; i < DOS_VOLUMES; i++) {
        dev = vol_dev(i);
        if (os->part_span(dev) <= 0)
            continue;
        v = 0;
        os->card_read((char *)&v, os->part_base(dev) + 21, 1);
        if (v == DFS_VERSION_BYTE) {
            *anybyte = 1;
            if (i == 0)
                *byte0 = 1;
        } else if (v == DFS_VERSION_SPACE) {
            *anybyte = 1;
            *anyspace = 1;
        }
    }
}

static int repair(int unattended)
{
    int anybyte, anyspace, byte0, had_cfg, had_auto, write_auto, bigthere, have;   /* bigthere: the big commands already on the volume (BIG_*) */

    tgt = DOS_DEV_MEM;

    os->puts("Repairing V32DOS on the memory card. Your files are not touched.\n\n");
    card_needs(&anybyte, &anyspace, &byte0);
    if (anybyte && !os->device_line("BYTEADDR.SYS")) {
        os->puts("BYTEADDR.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    if (anyspace && !os->device_line("SPACESAVE.SYS")) {
        os->puts("SPACESAVE.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    if (dfs_state[DOS_DEV_MEM] != DOS_ST_READY)
        dfs_driver_changed(0);
    if (dfs_state[DOS_DEV_MEM] != DOS_ST_READY) {
        os->puts("MEM: cannot be read; use the other choice, to erase and install.\n");
        return 0;
    }
    os->puts("Drivers needed: ");
    if (!anybyte && !anyspace)
        os->puts("none");
    if (anybyte)
        os->puts("BYTEADDR.SYS ");
    if (anyspace)
        os->puts("SPACESAVE.SYS");
    os->putc('\n');

    had_cfg = read_text("MEM:\\CONFIG.SYS", old, 700);
    if (!had_cfg)
        old[0] = '\0';
    tgt = find_target(old);
    if (tgt != DOS_DEV_MEM) {
        if (dfs_state[tgt] != DOS_ST_READY) {
            os->puts(dfs_devname(tgt));
            os->puts(" holds the commands (CONFIG.SYS says so) but cannot be read.\n");
            os->puts("Use the Volume choice to format it, or erase and install again.\n");
            return 0;
        }
        os->puts("The commands are on ");
        os->puts(dfs_devname(tgt));
        os->puts("; MEM: boots and loads the drivers.\n");
    }
    had_auto = os->exists("MEM:\\AUTOEXEC.BAT");
    write_auto = !had_auto;
    if (had_auto && !unattended)
        write_auto = ask_yn("Replace your AUTOEXEC.BAT with the standard one", 0);
    bigthere = 0;
    scopy(pathbuf, dfs_devname(tgt));
    sappend(pathbuf, "\\DOS\\ZM.COM");
    if (os->exists(pathbuf))
        bigthere |= BIG_ZM;
    scopy(pathbuf, dfs_devname(tgt));
    sappend(pathbuf, "\\DOS\\ASM.COM");
    if (os->exists(pathbuf))
        bigthere |= BIG_ASM;
    scopy(pathbuf, dfs_devname(tgt));
    sappend(pathbuf, "\\DOS\\BASIC.COM");
    if (os->exists(pathbuf))
        bigthere |= BIG_BASIC;
    have = os->free_units(tgt) + reclaimable();
    /* the commands first: a small file written earlier could take the one hole a big one needs */
    if (!install_commands(have, bigthere == 0 && !unattended, bigthere, unattended))
        return 0;
    os->puts(had_cfg ? "Rewriting CONFIG.SYS (other lines kept)\n" : "Writing CONFIG.SYS\n");
    if (!write_config(anybyte, anyspace, had_cfg))
        return 0;
    if (write_auto) {
        os->puts("Writing AUTOEXEC.BAT\n");
        if (!write_autoexec())
            return 0;
    }
    os->putc('\n');
    os->puts(dfs_devname(tgt));
    os->puts(" has ");
    put_num(os->free_units(tgt));
    os->putc(' ');
    os->puts(dfs_unit(tgt));
    os->puts("s free.\n");
    return 1;
}

/* ---- a new installation -------------------------------------------------------- */

/* the words a volume of `size` (0: an equal share among those asking for one) has for files */
static int estimate(int size, int fixed, int shares, int mode1)
{
    int w = size;

    if (w == 0)
        w = shares > 0 ? (CARD_USABLE - PART_FIRST - fixed) / shares : 0;
    if (mode1)
        return w * 4 - DFS_BDATA_START * 4;
    return w - DFS_DATA_START;
}

static int install(int dflt)
{
    char line[40];
    int size[DOS_VOLUMES];
    int mode[DOS_VOLUMES];
    int space[DOS_VOLUMES];
    int count, i, n, c, anybyte = 0, anyspace = 0, ok;
    int fixed = 0, shares = 0, cap, core, cc, bc, k, t = 0, spread = 0, confirm = 0;

    os->puts("SETUP divides the memory card into volumes, formats them, and puts\n");
    os->puts("V32DOS on the first one (MEM:), which is the volume that boots.\n");
    for (i = 0; i < DOS_VOLUMES; i++) {
        size[i] = 0;
        mode[i] = 0;
        space[i] = 0;
    }
    count = 1;
    tgt = DOS_DEV_MEM;
    if (!dflt) {
        os->puts("Number of volumes (1-8, ENTER = the defaults, ESC to cancel)? ");
        os->flush();
        for (;;) {
            c = os->getkey();
            if ((c >= '1' && c <= '8') || c == 27 || c == 13 || c == 10)
                break;
        }
        if (c == 27) {
            os->puts("\nCancelled.\n");
            return 0;
        }
        if (c == 13 || c == 10) {
            os->puts("defaults\n");
            dflt = 1;
            confirm = 1;
        } else {
            count = c - '0';
            os->putd(count);
            os->putc('\n');
        }
    }
    if (!dflt) {
        os->puts("The volumes share ");
        put_num(CARD_USABLE - PART_FIRST);
        os->puts(" words. Sizes are in words, or K (1024 words) or M; at\n");
        os->puts("least 16K. ENTER takes an equal share of what is left.\n");
        os->puts("Word addressing stores a character per word and needs no driver; byte\n");
        os->puts("addressing (BYTEADDR.SYS) stores four, so a volume holds four times as much.\n");
        os->puts("Compression (SPACESAVE.SYS) makes a volume hold 2 to 6 times more, but\n");
        os->puts("the first volume cannot be compressed: it has to be read at boot.\n");
        for (i = 0; i < count; i++) {
            os->putc('\n');
            os->puts(dfs_devname(vol_dev(i)));
            os->puts(" size? ");
            os->flush();
            os->getline(line, 40);
            n = parse_size(line);
            if (n < 0 || (n > 0 && n < PART_MIN)) {
                os->puts("That is not a size. Cancelled.\n");
                return 0;
            }
            size[i] = n;
            os->puts("  Addressing: W = word, B = byte (ENTER = word)? ");
            os->flush();
            for (;;) {
                c = os->getkey();
                if (c == 'w' || c == 'W' || c == 'b' || c == 'B' || c == 13 || c == 10)
                    break;
            }
            mode[i] = (c == 'b' || c == 'B') ? 1 : 0;
            os->puts(mode[i] ? "Byte\n" : "Word\n");
            if (mode[i])
                anybyte = 1;
            if (i > 0) {
                os->puts("  Compression: 2-6 = n:1, ENTER = none? ");
                os->flush();
                for (;;) {
                    c = os->getkey();
                    if ((c >= '2' && c <= '6') || c == 13 || c == 10 || c == 'n' || c == 'N')
                        break;
                }
                if (c >= '2' && c <= '6') {
                    space[i] = c - '0';
                    os->putd(space[i]);
                    os->puts(":1\n");
                    anyspace = 1;
                } else {
                    os->puts("None\n");
                }
            }
        }

        os->puts("\nPlan:\n");
        for (i = 0; i < count; i++) {
            os->puts("  ");
            os->puts(dfs_devname(vol_dev(i)));
            os->puts("  ");
            if (size[i] == 0) {
                os->puts("equal share");
            } else {
                put_num(size[i]);
                os->puts(" words");
            }
            os->puts(mode[i] ? ", byte-addressed" : ", word-addressed");
            if (space[i]) {
                os->puts(", compressed ");
                os->putd(space[i]);
                os->puts(":1");
            }
            os->putc('\n');
        }
        if (count > 1) {
            os->puts("\nWhere do the commands go? Normally on MEM:. Choose a later volume and\n");
            os->puts("MEM: stays a small word-addressed volume that only boots: it holds\n");
            os->puts("CONFIG.SYS and AUTOEXEC.BAT (16K words is plenty), loads the drivers,\n");
            os->puts("and V32DOS itself lives on the volume you choose, byte-addressed or\n");
            os->puts("compressed if you made it so.\n");
            os->puts("Commands on volume 1-");
            os->putd(count);
            os->puts(" (ENTER = 1)? ");
            os->flush();
            for (;;) {
                c = os->getkey();
                if ((c >= '1' && c < '1' + count) || c == 13 || c == 10)
                    break;
            }
            t = (c >= '1' && c < '1' + count) ? c - '1' : 0;
            tgt = vol_dev(t);
            os->puts(dfs_devname(tgt));
            os->putc('\n');
        }
    }
    for (;;) {
        n = 0;
        fixed = 0;
        shares = 0;
        for (i = 0; i < count; i++) {
            n += size[i] > 0 ? size[i] : PART_MIN;
            if (size[i] > 0)
                fixed += size[i];
            else
                shares++;
        }
        if (n > CARD_USABLE - PART_FIRST) {
            os->puts("\nThose sizes do not fit on the card. Run SETUP again.\n");
            return 0;
        }
        cap = estimate(size[t], fixed, shares, mode[t]);
        if (space[t])
            cap *= 2;                   /* at least */
        core = set_size(0, 0, mode[t], t == 0, &cc);
        if (!(dflt && count == 1 && core + 64 >= cap))
            break;
        /* The commands do not fit on one word-addressed volume the size of the card: take the
         * layout that works instead, a small word-addressed MEM: that boots (CONFIG.SYS,
         * AUTOEXEC.BAT, BYTEADDR.SYS) and a byte-addressed MEM2: with the rest and the commands. */
        count = 2;
        size[0] = PART_MIN;
        size[1] = 0;
        mode[0] = 0;
        mode[1] = 1;
        anybyte = 1;
        t = 1;
        tgt = vol_dev(1);
        spread = 1;
    }
    set_size(BIG_ALL, 1, mode[t], 0, &bc);
    os->puts("\n");
    os->puts(dfs_devname(tgt));
    os->puts(" will hold about ");
    put_num(cap);
    os->putc(' ');
    os->puts(mode[t] ? "bytes" : "words");
    os->puts(".\nThe commands need ");
    put_num(core);
    os->puts(".\n");
    if (bc > 0) {
        os->puts("BASIC, ZM and ASM, each if it fits: ");
        for (i = 0; i < 3; i++) {
            if (!(source_big() & big_order[i]))
                continue;
            k = set_size(big_order[i], 1, mode[t], 0, &c);
            os->putc('+');
            put_num(k);
            os->puts(core + k + 64 >= cap ? " (too much)" : "");
            os->putc(' ');
        }
        os->putc('\n');
    }
    if (core + 64 >= cap) {
        os->puts("\nThe commands do not fit on ");
        os->puts(dfs_devname(tgt));
        os->puts(". Nothing was changed.\n");
        os->puts("Run SETUP again with two volumes: a small word-addressed MEM: that boots,\n");
        os->puts("and a byte-addressed MEM2: for the commands (ENTER at the number of\n");
        os->puts("volumes takes that layout).\n");
        return 0;
    }
    if (dflt) {
        if (spread) {
            os->puts("\nDefaults: the commands do not fit on one word-addressed volume, so two:\n");
            os->puts("  MEM:   16K words, word addressed, boots\n");
            os->puts("  MEM2:  the rest of the card, byte addressed, the commands\n");
        } else {
            os->puts("\nDefaults: one volume (MEM:) the size of the card, word addressing.\n");
        }
    }
    if (!dflt || confirm) {
        os->puts("\nEVERYTHING on the memory card will be erased!\n");
        if (!ask_yn("Install", 0)) {
            os->puts("Cancelled.\n");
            return 0;
        }
    } else {
        os->puts("The memory card is erased.\n");
    }

    if (anybyte && !os->device_line("BYTEADDR.SYS")) {
        os->puts("BYTEADDR.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    if (anyspace && !os->device_line("SPACESAVE.SYS")) {
        os->puts("SPACESAVE.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    os->puts("Partitioning and formatting...\n");
    os->flush();
    if (!os->partition(count, size, mode)) {
        os->puts("The card could not be prepared (the sizes do not fit?).\n");
        return 0;
    }
    ok = 1;
    for (i = 1; i < count && ok; i++)
        if (space[i]) {
            os->puts("Compressing ");
            os->puts(dfs_devname(vol_dev(i)));
            os->puts("...\n");
            os->flush();
            if (!os->format(vol_dev(i), mode[i], space[i])) {
                os->puts("Could not compress ");
                os->puts(dfs_devname(vol_dev(i)));
                os->puts(": ");
                os->print_error();
                ok = 0;
            }
        }
    if (!ok)
        return 0;

    os->puts("Writing CONFIG.SYS and AUTOEXEC.BAT\n");
    old[0] = '\0';
    if (!write_config(anybyte, anyspace, 0) || !write_autoexec())
        return 0;
    return install_commands(os->free_units(tgt), !dflt, BIG_ALL, dflt);
}

/* ---- reformat one data volume --------------------------------------------------- */

/* Gives MEM2: .. MEM8: (a volume that exists) a new format -- word or byte addressing, with or
 * without SpaceSave -- and leaves MEM: and the other volumes alone. CONFIG.SYS is rewritten for the
 * drivers the card then needs. A new volume, or a different division, needs the card laid out
 * again: that is the Erase choice. */
static int volumes(int unattended)
{
    int i, n = 0, c, dev, vol, mode = 0, space = 0, anybyte, anyspace, byte0, had_cfg;

    os->puts("Reformat a volume. MEM: and the other volumes are not touched.\n\n");
    for (i = 1; i < DOS_VOLUMES; i++) {
        dev = vol_dev(i);
        if (os->part_span(dev) <= 0)
            continue;
        n++;
        os->puts("  ");
        os->puts(dfs_devname(dev));
        os->puts("  ");
        put_num(os->part_span(dev));
        os->puts(" words\n");
    }
    if (n == 0) {
        os->puts("This card has only MEM:. To add volumes, use Erase and install again.\n");
        return 0;
    }
    if (unattended)
        return 0;
    os->puts("\nWhich volume (2-4, ESC to cancel)? ");
    os->flush();
    for (;;) {
        c = os->getkey();
        if (c == 27)
            break;
        if (c >= '2' && c <= '4' && os->part_span(vol_dev(c - '1')) > 0)
            break;
    }
    if (c == 27) {
        os->puts("\nCancelled.\n");
        return 0;
    }
    os->putc(c);
    os->putc('\n');
    vol = c - '1';
    dev = vol_dev(vol);

    os->puts("  Addressing: W = word, B = byte (ENTER = word)? ");
    os->flush();
    for (;;) {
        c = os->getkey();
        if (c == 'w' || c == 'W' || c == 'b' || c == 'B' || c == 13 || c == 10)
            break;
    }
    mode = (c == 'b' || c == 'B') ? 1 : 0;
    os->puts(mode ? "Byte\n" : "Word\n");
    os->puts("  Compression: 2-6 = n:1, ENTER = none? ");
    os->flush();
    for (;;) {
        c = os->getkey();
        if ((c >= '2' && c <= '6') || c == 13 || c == 10 || c == 'n' || c == 'N')
            break;
    }
    if (c >= '2' && c <= '6') {
        space = c - '0';
        os->putd(space);
        os->puts(":1\n");
    } else {
        os->puts("None\n");
    }
    os->puts("\nEVERYTHING on ");
    os->puts(dfs_devname(dev));
    os->puts(" will be erased!\n");
    if (!ask_yn("Format", 0)) {
        os->puts("Cancelled.\n");
        return 0;
    }
    if ((mode || space) && !os->device_line("BYTEADDR.SYS")) {
        os->puts("BYTEADDR.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    if (space && !os->device_line("SPACESAVE.SYS")) {
        os->puts("SPACESAVE.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    /* a volume that is compressed now needs SpaceSave to be replaced too */
    card_needs(&anybyte, &anyspace, &byte0);
    if (anybyte && !os->device_line("BYTEADDR.SYS")) {
        os->puts("BYTEADDR.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    if (anyspace && !os->device_line("SPACESAVE.SYS")) {
        os->puts("SPACESAVE.SYS could not be loaded. Cancelled.\n");
        return 0;
    }
    os->puts("Formatting ");
    os->puts(dfs_devname(dev));
    os->puts("...\n");
    os->flush();
    if (!os->format(dev, mode, space)) {
        os->puts("Could not format ");
        os->puts(dfs_devname(dev));
        os->puts(": ");
        os->print_error();
        return 0;
    }
    card_needs(&anybyte, &anyspace, &byte0);
    had_cfg = read_text("MEM:\\CONFIG.SYS", old, 700);
    if (!had_cfg)
        old[0] = '\0';
    os->puts("Rewriting CONFIG.SYS for the drivers the volumes need\n");
    if (!write_config(anybyte, anyspace, had_cfg))
        return 0;
    return 1;
}

/* ---- main ---------------------------------------------------------------------- */

/* ---- /T:DISKn: the commands on a host disk volume ------------------------------ */

/* The volume `tname` of the host disk holds the commands; DISK: boots (its CONFIG.SYS names the
 * volume and the drivers, its AUTOEXEC.BAT sets the PATH). Nothing is partitioned or formatted:
 * prepare the disk first (FDISK, FORMAT). Run with V32DEV.SYS and the drivers the volume needs
 * loaded, since the volume has to be readable. */
static int install_disk(int unattended)
{
    int d, anybyte, anyspace, had_cfg, had_auto, write_auto, bigthere, have;

    d = dos_dev_by_name(tname);
    if (d < 0 || d == DOS_DEV_CART || d == DOS_DEV_BIOS) {
        os->puts("SETUP: the target must be a volume that can be written (MEM:, MEM2:, DISK:, DISK2:, RAM: ...).\n");
        return 0;
    }
    tgt = d;
    if (DOS_DEV_IS_DISK(d))             /* the volume that boots: DISK: for a host disk, MEM: for the card, itself for a RAM disk */
        bootv = DOS_DEV_DISK;
    else if (DOS_DEV_IS_CARD(d))
        bootv = DOS_DEV_MEM;
    else
        bootv = d;
    if (dfs_state[bootv] != DOS_ST_READY) {
        os->puts(dfs_devname(bootv));
        os->puts(" is not ready. ");
        if (bootv == DOS_DEV_DISK)
            os->puts("Is V32DEV.SYS loaded, and is the disk prepared (FDISK, FORMAT)?\n");
        else
            os->puts("Is there a card with V32DOS on it?\n");
        return 0;
    }
    if (dfs_state[tgt] != DOS_ST_READY) {
        os->puts(dfs_devname(tgt));
        os->puts(" is not ready. Format it (FORMAT ");
        os->puts(dfs_devname(tgt));
        os->puts(") and load its drivers (BYTEADDR.SYS, SPACESAVE.SYS) first.\n");
        return 0;
    }
    if (!os->writable(tgt) || !os->writable(bootv))
        return 0;                       /* print_error said why */
    anybyte = dfs_unit(tgt)[0] == 'b' || dfs_unit(bootv)[0] == 'b';
    anyspace = os->driver_serving(tgt, 2) || os->driver_serving(bootv, 2);
    os->puts("Installing V32DOS on ");
    os->puts(dfs_devname(tgt));
    if (tgt != bootv) {
        os->puts(", booting from ");
        os->puts(dfs_devname(bootv));
    }
    os->puts(". Your files are not touched.\n\nDrivers needed: ");
    if (!anybyte && !anyspace)
        os->puts("none");
    if (anybyte)
        os->puts("BYTEADDR.SYS ");
    if (anyspace)
        os->puts("SPACESAVE.SYS");
    os->putc('\n');
    scopy(pathbuf, dfs_devname(bootv));
    sappend(pathbuf, "\\CONFIG.SYS");
    had_cfg = read_text(pathbuf, old, 700);
    if (!had_cfg)
        old[0] = '\0';
    scopy(pathbuf, dfs_devname(bootv));
    sappend(pathbuf, "\\AUTOEXEC.BAT");
    had_auto = os->exists(pathbuf);
    write_auto = !had_auto;
    if (had_auto && !unattended)
        write_auto = ask_yn("Replace your AUTOEXEC.BAT with the standard one", 0);
    bigthere = 0;
    scopy(pathbuf, dfs_devname(tgt));
    sappend(pathbuf, "\\DOS\\ZM.COM");
    if (os->exists(pathbuf))
        bigthere |= BIG_ZM;
    scopy(pathbuf, dfs_devname(tgt));
    sappend(pathbuf, "\\DOS\\ASM.COM");
    if (os->exists(pathbuf))
        bigthere |= BIG_ASM;
    scopy(pathbuf, dfs_devname(tgt));
    sappend(pathbuf, "\\DOS\\BASIC.COM");
    if (os->exists(pathbuf))
        bigthere |= BIG_BASIC;
    have = os->free_units(tgt) + reclaimable();
    if (!install_commands(have, bigthere == 0 && !unattended, bigthere ? bigthere : BIG_ALL, unattended))
        return 0;
    os->puts(had_cfg ? "Rewriting CONFIG.SYS (other lines kept)\n" : "Writing CONFIG.SYS\n");
    if (!write_config(anybyte, anyspace, had_cfg))
        return 0;
    if (write_auto) {
        os->puts("Writing AUTOEXEC.BAT\n");
        if (!write_autoexec())
            return 0;
    }
    os->putc('\n');
    os->puts(dfs_devname(tgt));
    os->puts(" has ");
    put_num(os->free_units(tgt));
    os->putc(' ');
    os->puts(dfs_unit(tgt));
    os->puts("s free.\n");
    diskmode = 1;
    if (bootv == DOS_DEV_RAM || (bootv >= DOS_DEV_RAM1 && bootv <= DOS_DEV_RAM7)) {
        scopy(endmsg, "SETUP is complete. RAM disks are emptied at power off.\n");
        scopy(endmsg2, "\nSETUP is complete. RAM disks are emptied at power off.\nPress any key to leave SETUP.");
    } else {
        scopy(endmsg, "SETUP is complete. Restart the console to boot from ");
        sappend(endmsg, dfs_devname(bootv));
        sappend(endmsg, "\n");
        scopy(endmsg2, "\nSETUP is complete. V32DOS boots from ");
        sappend(endmsg2, dfs_devname(bootv));
        sappend(endmsg2, ".\nPress any key to leave SETUP.");
    }
    return 1;
}

static void run(void)
{
    char *t = os->args;
    int i, j, n, c, dflt = 0, rep = 0, vols = 0, force = 0, prompt = 0, have_old, unattended_t;

    for (i = 0; t[i] != '\0'; i++)
        if (t[i] == '/') {
            c = upch(t[i + 1]);
            if (c == 'P')
                prompt = 1;
            else if (c == 'D')
                dflt = 1;
            else if (c == 'R') {
                rep = 1;
                j = i + 2;
                if (t[j] == ':' && t[j + 1] != '\0' && t[j + 1] != ' ')
                    j++;
                while (t[j] == ' ' && t[j + 1] != '/' && t[j + 1] != '\0')
                    j++;
                n = 0;                          /* /R dev  or  /R:dev -- a volume to repair, not the card's MEM: */
                while (t[j] != '\0' && t[j] != ' ' && t[j] != '/' && t[j] != ':' && n < DOS_LINE_MAX - 1) {
                    tname[n] = upch(t[j]);
                    n++;
                    j++;
                }
                tname[n] = '\0';
                if (n > 0) {
                    if (t[j] == ':')
                        j++;
                    i = j - 1;
                }
            }
            else if (c == 'V')
                vols = 1;
            else if (c == 'F')
                force = 1;
            else if (c == 'T') {
                j = i + 2;
                if (t[j] == ':')
                    j++;
                n = 0;
                while (t[j] != '\0' && t[j] != ' ' && t[j] != '/' && t[j] != ':' && n < DOS_LINE_MAX - 1) {
                    tname[n] = upch(t[j]);
                    n++;
                    j++;
                }
                tname[n] = '\0';
                i = j - 1;
            } else if (c == 'S') {
                j = i + 2;
                if (t[j] == ':')
                    j++;
                while (t[j] == ' ')
                    j++;
                n = 0;
                while (t[j] != '\0' && t[j] != ' ' && t[j] != '/' && n < DOS_LINE_MAX - 1) {
                    if (t[j] != ':') {
                        srcname[n] = upch(t[j]);
                        n++;
                    }
                    j++;
                }
                srcname[n] = '\0';
                i = j - 1;
            } else {
                unatt = 1;
                os->puts("SETUP [/P] [/D [/F]] [/R] [/V] [/S:device] [/T:DISKn:]\n\n");
                os->puts("  /P  ask first whether to run SETUP\n");
                os->puts("  /D  the defaults, no questions (a card with V32DOS is repaired)\n");
                os->puts("  /F  with /D: erase a card that has V32DOS on it\n");
                os->puts("  /R [dev]  repair: keep the files, rewrite CONFIG.SYS, copy the commands (any volume: DISK2:, RAM:)\n");
                os->puts("  /V  reformat one data volume (MEM2: .. MEM8:), leaving the rest\n");
                os->puts("  /T:dev  install on that prepared volume (DISK2:, RAM:, MEM2: ...); no partitioning\n");
                os->puts("  /S:D:  install from that device (its \\DOS\\*.COM), not from B: or C:\n");
                return;
            }
        }
    if (rep && tname[0] != '\0' && dos_dev_by_name(tname) == DOS_DEV_MEM)
        tname[0] = '\0';           /* /R MEM: is plain /R: the card's own repair */
    unatt = dflt || rep;
    unattended_t = dflt || rep;
    if (prompt) {
        if (!os->card_present()) {
            os->puts("\nNo memory card is inserted. Insert one and run SETUP to install V32DOS.\n");
            return;
        }
        os->puts("\nWelcome to V32DOS.\n");
        if (!ask_yn("Run SETUP now to install V32DOS on the memory card", 1))
            return;
        os->putc('\n');
    }
    if (tname[0] == '\0' && !os->card_present()) {
        os->puts("There is no memory card in the slot.\n");
        return;
    }
    /* the install source: the BIOS ROM disk when there is one (the whole set), else the cart */
    src = (dfs_state[DOS_DEV_BIOS] == DOS_ST_READY && os->exists("B:\\DOS\\DIR.COM")) ?
          DOS_DEV_BIOS : DOS_DEV_CART;
    if (srcname[0] != '\0') {                /* /S:device */
        src = dos_dev_by_name(srcname);
        if (src < 0 || dfs_state[src] != DOS_ST_READY) {
            os->puts("The install source ");
            os->puts(srcname);
            os->puts(": is not a device with a volume.\n");
            os->set_errorlevel(1);
            return;
        }
        scopy(pathbuf, dfs_devname(src));
        sappend(pathbuf, "\\DOS\\DIR.COM");
        if (!os->exists(pathbuf)) {
            os->puts(dfs_devname(src));
            os->puts(" has no V32DOS install set (\\DOS\\DIR.COM and the other commands).\n");
            os->set_errorlevel(1);
            return;
        }
    }
    os->puts("Install source: ");
    os->puts(dfs_devname(src));
    os->puts("\n\n");

    if (tname[0] != '\0') {                 /* /T:DISKn: the volume is already prepared */
        done = install_disk(unattended_t);
        return;
    }
    have_old = dfs_state[DOS_DEV_MEM] == DOS_ST_READY || dfs_locked[DOS_DEV_MEM];
    if (rep) {
        if (!have_old) {
            os->puts("There is no V32DOS volume on the memory card to repair.\n");
            return;
        }
        done = repair(1);
        return;
    }
    if (vols) {
        if (!have_old) {
            os->puts("There is no V32DOS volume on the memory card.\n");
            return;
        }
        if (dfs_state[DOS_DEV_MEM] != DOS_ST_READY) {
            os->puts("MEM: cannot be read; run SETUP /R first.\n");
            return;
        }
        vmode = 1;
        done = volumes(0);
        return;
    }
    if (have_old && dflt && !force) {
        done = repair(1);
        return;
    }
    if (have_old && !dflt) {
        os->puts("V32DOS is already installed on this memory card.\n\n");
        os->puts("  R  Repair: rewrite CONFIG.SYS, copy the commands and drivers again.\n");
        os->puts("     Your files are kept.\n");
        os->puts("  V  Volume: reformat MEM2: .. MEM8: only, leaving MEM: and the rest.\n");
        os->puts("  E  Erase the card and install V32DOS from scratch.\n\n");
        os->puts("Repair, Volume or Erase (R/V/E, ESC to cancel)? ");
        os->flush();
        for (;;) {
            c = os->getkey();
            if (c == 'r' || c == 'R' || c == 'e' || c == 'E' || c == 'v' || c == 'V' || c == 27)
                break;
        }
        if (c == 27) {
            os->puts("\nCancelled.\n");
            return;
        }
        os->putc(c);
        os->puts("\n\n");
        if (c == 'r' || c == 'R') {
            done = repair(0);
            return;
        }
        if (c == 'v' || c == 'V') {
            if (dfs_state[DOS_DEV_MEM] != DOS_ST_READY) {
                os->puts("MEM: cannot be read; choose Repair first.\n");
                return;
            }
            vmode = 1;
            done = volumes(0);
            return;
        }
    }
    done = install(dflt);
}

void main(void)
{
    look_on();
    run();
    if (unatt) {                        /* what it said stays on the screen, on the old paper */
        look_off(0);
        os->puts(done ? (vmode ? "The volume was reformatted. Restart the console to load its drivers.\n" :
                                 (diskmode ? endmsg :
                                 "SETUP is complete. Restart the console to boot from MEM:.\n")) :
                        "SETUP ended without changes.\n");
    } else {
        os->puts(done ? (vmode ? "\nThe volume is ready; CONFIG.SYS loads its drivers at the next start.\nPress any key to leave SETUP." :
                                        (diskmode ? endmsg2 :
                                        "\nSETUP is complete. V32DOS boots from MEM:.\nPress any key to leave SETUP.")) :
                        "\nSETUP did not install anything. Press any key.");
        os->flush();
        os->getkey();
        look_off(1);
        os->puts(done ? (vmode ? "The volume was reformatted. Restart the console to load its drivers.\n" :
                                 (diskmode ? endmsg :
                                 "SETUP is complete. Restart the console to boot from MEM:.\n")) :
                        "SETUP ended without changes.\n");
    }
    os->set_errorlevel(done ? 0 : 1);
}
