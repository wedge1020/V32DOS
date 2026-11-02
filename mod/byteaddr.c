/* ****************************************************************************
 *  byteaddr.c -- BYTEADDR.SYS, byte addressing for V32DOS: a LOADABLE
 *  DRIVER MODULE. Built by tools/v32mod into C:\BYTEADDR.SYS (a binary file
 *  on the install disk) and loaded by DEVICE=BYTEADDR.SYS in CONFIG.SYS or
 *  by the BYTEADDR command; see src/loader.c.
 *
 *  A Vircon32 memory card (and the RAM) is an array of 32-bit words and the
 *  original V32DFS format kept one character in each: three bytes in four
 *  were wasted. BYTEADDR.SYS stores FOUR characters to a word (the first one
 *  in the low byte) and addresses everything by the byte, which makes a card
 *  hold four times as much. It is "V32DFS version 2":
 *
 *    0..19    the game signature, as in version 1
 *    20, 21   magic ("V3DF") and format version 2
 *    22, 23   reserved
 *    24..     DFS_ENTRIES directory entries of DFS_BENTRY_WORDS words:
 *               16 words  the file's full path, 4 characters to a word,
 *                         NUL padded (DOS_MAX_PATH characters at most)
 *               1 word    its start, in BYTES from the first byte of the
 *                         device (byte n is in word n/4, at bit 8*(n%4))
 *               1 word    its size in BYTES; -1 is a directory
 *    then     the files, each one contiguous run of bytes starting at byte
 *             DFS_BDATA_START * 4, placed first fit like version 1. Files
 *             need not start on a word boundary: the writer fills in the
 *             bytes either side of a file that share a word with it.
 *
 *  Only the signature and the header stay one word each, so that any version
 *  of V32DOS can recognize a card as its own, and tell a version 2 card from
 *  a version 1 card, without this driver.
 *
 *  Switched on, for the devices it serves (MEM:, RAM:, or both):
 *
 *    - FDISK, FORMAT, and the preparation of a blank card make version 2
 *      volumes (FORMAT /W still makes a version 1 volume),
 *    - version 2 volumes can be used. While it is off a version 2 card is
 *      "locked": mounted, its directory read (CONFIG.SYS is fetched from the
 *      boot device before any driver is on, to see whether one is wanted),
 *      but every file operation refused. That read-only half is not in this
 *      module's file alone: V32DOS carries it as a placeholder entry for the
 *      driver (bya_read.h, the one source both include), so that a card
 *      can name the driver that unlocks it.
 *
 *  Version 1 volumes are never touched; both kinds live side by side.
 *
 *  The rest of V32DOS is unaware: a file in RAM is still one character per
 *  word, and dfs_read/dfs_write (fs.c) pass through the driver table for
 *  byte devices to pack and unpack. A byte holds 0-255, so characters are
 *  stored mod 256.
 *
 *  This module also holds the BYTEADDR command, which shows the driver's
 *  state and can switch it on from the prompt. It uses nothing of V32DOS
 *  but the API table (mod/dosmod.h).
 * ****************************************************************************/

#include "dosmod.h"
#include "bya_read.h"

static struct dos_driver bya_driver;    /* its entry in the driver table
                                           (driver.c); .loaded: it is on */
static int bya_on[DOS_DEVICES];         /* ...for this device */

/* does the driver serve this device? */
static int bya_active(int device)
{
    if (os->is_ram(device))             /* RAM1: ... follow RAM: */
        device = DOS_DEV_RAM;
    else if (DOS_DEV_IS_CARD(device))   /* MEM2: ... are volumes of the same card */
        device = DOS_DEV_MEM;
    else if (DOS_DEV_IS_DISK(device))     /* DISK2: ... follow DISK: */
        device = DOS_DEV_DISK;
    return bya_driver.loaded && bya_on[device];
}

/* n bytes (the low 8 bits of each word of src) -> byte offset boff of the
 * device. A word shared with bytes that are not ours is read first, so
 * those stay as they were. */
static void bya_write(int device, int *src, int boff, int n)
{
    int k, take, nw, i, sh, wi, word;

    while (n > 0) {
        k = boff & 3;
        take = BYA_CHUNK * 4 - k;
        if (take > n)
            take = n;
        nw = (k + take + 3) >> 2;
        if (k != 0 || take < 4)         /* the first word is only partly ours */
            dfs_wread(device, (char *)bya_wbuf, boff >> 2, 1);
        if (((k + take) & 3) != 0 && nw > 1)       /* so is the last one */
            dfs_wread(device, (char *)&bya_wbuf[nw - 1],
                      (boff >> 2) + nw - 1, 1);
        sh = k << 3;
        wi = 0;
        word = bya_wbuf[0];
        for (i = 0; i < take; i++) {
            word = (word & ~(255 << sh)) | ((src[i] & 255) << sh);
            sh += 8;
            if (sh == 32) {
                bya_wbuf[wi] = word;
                sh = 0;
                wi++;
                word = bya_wbuf[wi];
            }
        }
        if (sh != 0)
            bya_wbuf[wi] = word;
        dfs_wwrite(device, (char *)bya_wbuf, boff >> 2, nw);
        src += take;
        boff += take;
        n -= take;
    }
}

/* the DFS_BENTRY_WORDS words that directory entry i of the device is stored as -> buf */
static void bya_encode_entry(int device, int i, int *buf)
{
    struct dfs_entry *e;
    int j, k, w, c, ended;

    e = &dfs_dir[device][i];
    ended = 0;
    for (j = 0; j < 16; j++) {
        w = 0;
        for (k = 0; k < 4; k++) {
            c = 0;
            if (!ended && j * 4 + k < DOS_MAX_PATH) {
                c = e->path[j * 4 + k] & 255;
                if (c == 0)
                    ended = 1;
            }
            w |= c << (k << 3);
        }
        buf[j] = w;
    }
    buf[16] = e->start;
    buf[17] = e->size;
}

/* directory entry i of the device <- dfs_dir[device][i] */
static void bya_write_entry(int device, int i)
{
    int buf[DFS_BENTRY_WORDS];

    bya_encode_entry(device, i, buf);
    dfs_wwrite(device, (char *)buf, DFS_DIR_START + i * DFS_BENTRY_WORDS,
               DFS_BENTRY_WORDS);
}

/* the device's whole directory <- dfs_dir[device], in a few large writes: one write call per entry
 * (192 of them) is a round trip each on a host disk, and FDISK and FORMAT were waiting for them */
#define BYA_DIR_BATCH 96                /* entries per write: 1728 words, one request of a host disk */
static int bya_dbuf[BYA_DIR_BATCH * DFS_BENTRY_WORDS];

static void bya_write_dir(int device)
{
    int i, j, n;

    for (i = 0; i < DFS_ENTRIES; i += BYA_DIR_BATCH) {
        n = DFS_ENTRIES - i;
        if (n > BYA_DIR_BATCH)
            n = BYA_DIR_BATCH;
        for (j = 0; j < n; j++)
            bya_encode_entry(device, i + j, bya_dbuf + j * DFS_BENTRY_WORDS);
        dfs_wwrite(device, (char *)bya_dbuf, DFS_DIR_START + i * DFS_BENTRY_WORDS,
                   n * DFS_BENTRY_WORDS);
    }
}

/* ---- loading the driver --------------------------------------------------------- */

/* The arguments of the driver, as on a DEVICE= line or after BYTEADDR ON:
 * /MEM, /RAM and /DISK (also MEM: and RAM:, or just M and R) choose the devices (RAM
 * stands for every RAM disk, RAM1: ... RAM7: too, DISK for the host disks DISK: ... DISK8:);
 * none chosen means all. Returns 0 for an argument it does not know. */
static int bya_parse(char *args, int *mem, int *ram, int *disk)
{
    char tok[16];
    int i = 0, j, d;

    *mem = 0;
    *ram = 0;
    *disk = 0;
    for (;;) {
        while (args[i] == ' ' || args[i] == '\t')
            i++;
        if (args[i] == '\0')
            break;
        j = 0;
        if (args[i] == '/' || args[i] == '-')
            i++;
        while (args[i] != '\0' && args[i] != ' ' && args[i] != '\t' &&
               args[i] != ':') {
            if (j < 15) {
                tok[j] = upch(args[i]);
                j++;
            }
            i++;
        }
        if (args[i] == ':')
            i++;
        tok[j] = '\0';
        d = dos_dev_by_name(tok);
        if (d == DOS_DEV_MEM)
            *mem = 1;
        else if (d >= 0 && os->is_ram(d))
            *ram = 1;
        else if (DOS_DEV_IS_DISK(d))
            *disk = 1;
        else
            return 0;
    }
    if (!*mem && !*ram && !*disk) {
        *mem = 1;
        *ram = 1;
        *disk = 1;
    }
    return 1;
}

/* Switch the driver on for the devices the arguments name (added to those
 * already served). Returns 1, or 0 with a message when the arguments are
 * not understood: the driver stays as it was. */
static int bya_load(char *args)
{
    int mem, ram, disk;

    if (!bya_parse(args, &mem, &ram, &disk)) {
        os->puts("BYTEADDR.SYS: invalid switch: ");
        os->puts(args);
        os->putc('\n');
        return 0;
    }
    if (mem)
        bya_on[DOS_DEV_MEM] = 1;
    if (ram)
        bya_on[DOS_DEV_RAM] = 1;
    if (disk)
        bya_on[DOS_DEV_DISK] = 1;
    return 1;
}

/* which devices are served, for messages */
static void bya_show(void)
{
    if (!bya_driver.loaded) {
        os->puts("BYTEADDR.SYS is not loaded.\n");
        return;
    }
    os->puts("BYTEADDR.SYS is loaded for");
    if (bya_on[DOS_DEV_MEM])
        os->puts(" MEM:");
    if (bya_on[DOS_DEV_RAM])
        os->puts(" RAM:");
    if (bya_on[DOS_DEV_DISK])
        os->puts(" DISK:");
    os->putc('\n');
}

/* The BYTEADDR command: show the driver and the format of each device, or
 *   BYTEADDR ON [/MEM] [/RAM] [/DISK]     switch the driver on, as CONFIG.SYS would.
 * A card prepared before stays as it was; a RAM disk with files on it too
 * (FORMAT RAM: remakes it). */
static void cmd_byteaddr(char *tail)
{
    char word[12];
    int i = 0, j = 0, device;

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
            os->puts("Usage: BYTEADDR [ON [/MEM] [/RAM]]\n");
            return;
        }
        if (!dos_driver_load(&bya_driver, tail + i))
            return;
        dfs_driver_changed(0);
    }
    bya_show();
    for (device = 0; device < DOS_DEVICES; device++) {
        if (device == DOS_DEV_CART || device == DOS_DEV_BIOS ||
            dfs_state[device] == DOS_ST_ABSENT)
            continue;
        if (dfs_state[device] == DOS_ST_READY || dfs_locked[device]) {
            os->puts("  ");
            os->puts(dfs_devname(device));
            os->putc(' ');
            os->puts(dfs_unit(device));
            os->puts("-addressed");
            if (dfs_locked[device])
                os->puts(" (locked: driver not loaded)");
            os->putc('\n');
        }
    }
}

/* ---- the entry point ------------------------------------------------------------ */

/* Run by the loader once: fill in this driver's entry and put it in the
 * table. It replaces V32DOS's placeholder of the same name, and the
 * function pointers set here are what the storage layer calls from then on. */
void main(void)
{
    bya_driver.name = "BYTEADDR.SYS";
    bya_driver.command = "BYTEADDR";
    bya_driver.unit = "byte";
    bya_driver.format = DFS_VERSION_BYTE;
    bya_driver.per_word = 4;
    bya_driver.data_start = DFS_BDATA_START * 4;
    bya_driver.loaded = 0;
    bya_driver.load = bya_load;
    bya_driver.serves = bya_active;
    bya_driver.read = bya_read;
    bya_driver.write = bya_write;
    bya_driver.read_dir = bya_read_dir;
    bya_driver.write_dir = bya_write_dir;
    bya_driver.write_entry = bya_write_entry;
    bya_driver.show = bya_show;
    bya_driver.run = cmd_byteaddr;
    dos_driver_register(&bya_driver);
}
