/* ****************************************************************************
 *  V32DOS-fs.c -- the V32DOS file system, included by V32DOS.c.
 *
 *  Devices (all names case-insensitive, aliases in brackets):
 *
 *    M:   [MEM:, MEMCARD:]  the memory card, kept between sessions. On a
 *                           partitioned card (docs/BOOT.md) MEM: is the
 *                           first volume, MEM2: ... MEM8: the others
 *    R:   [RAM:]            a RAM disk: plain RAM, emptied every time the console
 *                           is on. RAM: is made at boot (DOS_RAMDISK_WORDS words)
 *                           and there can be more, RAM1: ... RAM7:, of any size
 *                           from DOS_RAMDISK_MIN to DOS_RAMDISK_MAX words: made
 *                           and removed while V32DOS runs (RAMDISK, CONFIG.SYS's
 *                           RAMDISK=, os->ramdisk_create)
 *    C:   [CART:]           the cartridge: V32DOS's install disk, files
 *                           baked into the ROM, read-only
 *    B:   [BIOS:]           V32BIOS's ROM volume, read-only: its files are
 *                           words in the BIOS, found through the address
 *                           V32BIOS leaves in the last word of RAM. Absent
 *                           without V32BIOS (dfs_mount_bios)
 *
 *  MEM: and R: share one directory format (V32DFS), the on-disk layout
 *  (words), written by dfs_format():
 *
 *    0..19    the game signature, "V32DOS DISK V1" zero-padded: the first
 *             20 words of a card say whose data it is, as every Vircon32
 *             game writes
 *    20, 21   magic ("V3DF") and format version
 *    22, 23   reserved
 *    24..     DFS_ENTRIES directory entries of DFS_ENTRY_WORDS words:
 *             the file's full path (DOS_MAX_PATH words, NUL padded),
 *             its start word and its size in words. size -1 is a
 *             directory (directories hold no data). An empty path is a
 *             free entry.
 *    then     the files, each one contiguous run of words, placed by
 *             first fit when it is written back, so files may grow or
 *             shrink freely from one save to the next
 *
 *  CART: has no such on-disk directory: dfs_mount_cart() builds its
 *  directory in RAM from the cart_files[] table baked into the program,
 *  and open files read straight from that ROM data (borrowed, not
 *  malloc'd, and never written to).
 *
 *  Files are held whole in RAM while open (malloc), like the libc's
 *  v32file.c; in RAM a file is one character per word.
 *
 *  Two on-media formats (the header's version word says which):
 *
 *    version 1  word-addressed, as above: one character per word, start and
 *               size count WORDS, so three quarters of every word is waste
 *    version 2  byte-addressed (the BYTEADDR.SYS driver, mod/byteaddr.c):
 *               four characters to a word, start and size count BYTES, the
 *               directory packed too (DFS_BENTRY_WORDS per entry), a card
 *               holds four times the files. A volume of this kind is
 *               "locked" until CONFIG.SYS (or the BYTEADDR command) turns
 *               the driver on.
 *
 *  Everything above this layer keeps seeing one character per word: only
 *  dfs_read/dfs_write/the directory transfers know which format a device
 *  has (dfs_drv[]), and a "unit" below is a word or a byte accordingly.
 *
 *  Paths: DOS style. Backslash (forward slash accepted too) separators,
 *  case-insensitive (stored upper case), "." and ".." resolved, device
 *  prefixes as above. "" is the root: cd \, DIR \. Every directory a
 *  file lives in is created automatically (mkdir -p semantics), so MD
 *  is only needed for empty directories.
 * ****************************************************************************/

/* (struct dfs_entry, the one directory entry, is in mod/dosapi.h: the
 * file's full path, its start and its size in the volume's units; size -1
 * is a directory; an empty path is a free entry. DFS_ENTRY_WORDS must stay
 * sizeof(struct dfs_entry).) */

/* a file open whole in RAM. handle 0..DOS_MAX_OPEN-1 into dos_files. */
struct dos_file {
    int used;              /* the slot is taken */
    int drive;
    char path[DOS_MAX_PATH];
    int writing;           /* 0: reading, 1: being built for close */
    int pos;                /* read/write position, in words */
    int size;               /* words of data so far */
    int dirty;              /* writing: not yet committed */
    int borrowed;           /* data is the cartridge's ROM, not malloc'd */
    int *data;              /* the whole file */
    int capacity;           /* words allocated at data */
};

/* the devices' mounted state */
static int dfs_state[DOS_DEVICES];    /* DOS_ST_* per device */
/* the directories: the fixed devices' are static, a RAM disk's (RAM1: and on) is
 * allocated when the disk is made and freed when it goes; NULL: no such device */
static struct dfs_entry dfs_dir_fixed[DOS_DEV_RAM1][DFS_ENTRIES];
static struct dfs_entry dfs_dir_card[DOS_DEV_MEM8 - DOS_DEV_MEM5 + 1][DFS_ENTRIES];   /* MEM5: .. MEM8: */
static struct dfs_entry *dfs_dir[DOS_DEVICES];
static struct dfs_entry dfs_dir_none[DFS_ENTRIES];   /* the directory of a device that is not there: always empty */
static int boot_hint_disk;            /* V32BIOS asked for a boot from DISK: (bit 31 of its mailbox word) */
static int bios_rom;                  /* B: the address of V32BIOS's ROM volume, 0: none (V32DOS.c main) */
static int bios_tone_start;           /* V32BIOS's TONE cell: the sound's loop start and end (0: none) */
static int bios_tone_end;
static int cart_rom;                  /* C: as a volume at the end of the cartridge (the kernel in the BIOS), or 0 */
static int cart_rom_words;            /* ...and the words it stores */
static int bios_rom_words;            /* ...and the words it stores (the rest of the volume reads as zero) */
static int *ram_data[DOS_DEVICES];    /* a RAM disk's words */
static int ram_words[DOS_DEVICES];    /* ...and how many (0: the disk does not exist) */

static struct dos_driver *dfs_drv[DOS_DEVICES];  /* the driver whose format the
                                          volume has; NULL: native (version 1) */
static int dfs_locked[DOS_DEVICES];   /* a driver's volume, driver not on */
static int dfs_format_mode = -1;      /* FORMAT /W (0) or /B (1); -1: driver's choice */
static int dfs_format_space = -1;     /* FORMAT /Sn: compressed at n:1; 0: not; -1: as it is */
static struct dos_driver *dfs_layer[DOS_DEVICES]; /* a compressed volume: the driver that holds it */
static int dfs_lspan[DOS_DEVICES];    /* ...and the size of the volume inside, in words */
static int dfs_io_error;              /* a write could not be done (a compressed volume is full) */

static struct dos_disk *dsk[DOS_DEVICES];  /* DISK: ... DISK8: the host disk a driver registered (NULL: none); a partitioned disk is one `dsk` for several devices */
static int dfs_base[DOS_DEVICES];     /* a card or host disk volume: its first word on the card / disk */
static int dfs_span[DOS_DEVICES];     /* ...and its length in words (0: no volume) */
static int card_parted;               /* the card has a boot sector and partitions */

static int dos_drive = DOS_DEV_MEM;   /* the current device */
static int dos_boot_dev = DOS_DEV_MEM;/* where this session booted from */
static char dos_cwd[DOS_DEVICES][DOS_MAX_PATH];   /* "" = root */
static int dos_errno;

/* ---- device names -------------------------------------------------------- */

/* a volume of the memory card: MEM:, MEM2: ... MEM8: */
static int dfs_is_card(int device)
{
    return DOS_DEV_IS_CARD(device);
}

/* DISK: ... DISK8: (the device numbers: a driver may not have registered one) */
static int dfs_is_disk(int device)
{
    return DOS_DEV_IS_DISK(device);
}

/* a RAM disk (the device number: it may not have been made): RAM:, RAM1: ... RAM7: */
static int dfs_is_ram(int device)
{
    return device == DOS_DEV_RAM || (device >= DOS_DEV_RAM1 && device <= DOS_DEV_RAM7);
}

/* 0 for RAM:, 1..7 for RAM1: ... RAM7: */
static int dfs_ram_index(int device)
{
    if (device == DOS_DEV_RAM)
        return 0;
    return device - DOS_DEV_RAM1 + 1;
}

static int dfs_ram_device(int index)
{
    if (index == 0)
        return DOS_DEV_RAM;
    return DOS_DEV_RAM1 + index - 1;
}

/* THE device table's names: one row per device number, so a name is found, printed and
 * told apart from the others in one place. `dev_name` is what V32DOS prints (with the colon),
 * `dev_alias` the short name (M: R: C: B: D:). A device number a driver is to fill (DISK:) has a
 * row like the rest; whether something is behind it is dfs_state[]. */
static char *dev_name[DOS_DEVICES] = {
    "MEM:", "RAM:", "CART:", "BIOS:", "MEM2:", "MEM3:", "MEM4:",
    "RAM1:", "RAM2:", "RAM3:", "RAM4:", "RAM5:", "RAM6:", "RAM7:",
    "DISK:", "DISK2:", "DISK3:", "DISK4:", "MEM5:", "MEM6:", "MEM7:", "MEM8:",
    "DISK5:", "DISK6:", "DISK7:", "DISK8:"
};
static char *dev_alias[DOS_DEVICES] = {
    "M", "R", "C", "B", "M2", "M3", "M4",
    "R1", "R2", "R3", "R4", "R5", "R6", "R7",
    "D", "D2", "D3", "D4", "M5", "M6", "M7", "M8",
    "D5", "D6", "D7", "D8"
};

static char *dfs_devname(int device)
{
    if (device < 0 || device >= DOS_DEVICES)
        return "BIOS:";
    return dev_name[device];
}

/* A device alias, upper case, without the colon. -1: no such device. */
static int dos_dev_by_name(char *name)
{
    int d, n;

    n = slen(name);
    for (d = 0; d < DOS_DEVICES; d++)
        if (streq(name, dev_alias[d]) ||
            (n == slen(dev_name[d]) - 1 && memcmp(name, dev_name[d], n) == 0))
            return d;
    /* the long names of the card's volumes: MEMCARD, MEMCARD2 ... */
    if (streq(name, "MEMCARD"))
        return DOS_DEV_MEM;
    if (streq(name, "MEMCARD2"))
        return DOS_DEV_MEM2;
    if (streq(name, "MEMCARD3"))
        return DOS_DEV_MEM3;
    if (streq(name, "MEMCARD4"))
        return DOS_DEV_MEM4;
    if (streq(name, "MEMCARD5"))
        return DOS_DEV_MEM5;
    if (streq(name, "MEMCARD6"))
        return DOS_DEV_MEM6;
    if (streq(name, "MEMCARD7"))
        return DOS_DEV_MEM7;
    if (streq(name, "MEMCARD8"))
        return DOS_DEV_MEM8;
    return -1;
}

/* what DIR shows as the volume label */
static char *dfs_volume(int device)
{
    if (dfs_is_ram(device))
        return "V32DOS RAM DISK";
    if (device == DOS_DEV_CART)
        return "V32DOS INSTALL DISK";
    if (device == DOS_DEV_BIOS)
        return "V32BIOS ROM DISK";
    if (dfs_is_disk(device))
        return "V32DOS HOST DISK";
    return "V32DOS DISK V1";
}

/* ---- raw access to a device's storage ------------------------------------- */

/* the device's size and the start of its data area, in units: words, or
 * bytes on a byte-addressed volume */
static int dfs_total(int device)
{
    int words = 0;

    if (dfs_is_ram(device))
        words = ram_words[device];
    if (dfs_is_card(device))
        words = dfs_layer[device] != 0 ? dfs_lspan[device] : dfs_span[device];
    if (dfs_is_disk(device) && dsk[device] != 0)
        words = dfs_layer[device] != 0 ? dfs_lspan[device] : dfs_span[device];
    if (dfs_drv[device] != 0)
        return words * dfs_drv[device]->per_word;
    return words;
}

static int dfs_dstart(int device)
{
    if (dfs_drv[device] != 0)
        return dfs_drv[device]->data_start;
    return DFS_DATA_START;
}

/* "word" or "byte", for messages */
static char *dfs_unit(int device)
{
    if (dfs_drv[device] != 0)
        return dfs_drv[device]->unit;
    return "word";
}

/* The words of a volume's own storage, below any compression layer: off counts from the volume's first
 * word and is already inside it. A card volume's are on the card, a host disk volume's on the disk (the
 * calls may take frames: the host answers through the memory card). 1 if done; 0 if not (a disk that did
 * not answer reads as zeros and says so in dos_errno and dfs_io_error). */
static int dfs_media_read(int device, char *buf, int off, int n)
{
    if (dfs_is_card(device)) {
        hdd_io(n);
        card_read_data(buf, dfs_base[device] + off, n);
        return 1;
    }
    if (dfs_is_disk(device) && dsk[device] != 0) {
        hdd_io(n);
        if (!dsk[device]->read(dsk[device]->id, (int *)buf, dfs_base[device] + off, n)) {
            memset(buf, 0, n);               /* the host did not answer: zeros, and the call says so */
            dos_errno = DOS_ERR_IO;
            dfs_io_error = 1;
            return 0;
        }
        return 1;
    }
    return 0;
}

static int dfs_media_write(int device, char *buf, int off, int n)
{
    if (dfs_is_card(device)) {
        if (!card_is_connected())
            return 0;
        hdd_io(n);
        card_write_data(buf, dfs_base[device] + off, n);
        return 1;
    }
    if (dfs_is_disk(device) && dsk[device] != 0 && !dsk[device]->readonly) {
        hdd_io(n);
        if (!dsk[device]->write(dsk[device]->id, (int *)buf, dfs_base[device] + off, n)) {
            dos_errno = DOS_ERR_IO;
            dfs_io_error = 1;
            return 0;
        }
        return 1;
    }
    return 0;
}

/* raw words of the device: the signature, the header, packed structures */
static void dfs_wread(int device, char *buf, int off, int n)
{
    int i;

    if (n <= 0)
        return;
    if (dfs_is_card(device) || (dfs_is_disk(device) && dsk[device] != 0)) {
        if (dfs_layer[device] != 0) {        /* the volume inside a compressed one */
            if (off < 0 || off >= dfs_lspan[device])
                return;
            if (off + n > dfs_lspan[device])
                n = dfs_lspan[device] - off;
            dfs_layer[device]->layer_read(device, (int *)buf, off, n);
            return;
        }
        if (off < 0 || off >= dfs_span[device])
            return;
        if (off + n > dfs_span[device])
            n = dfs_span[device] - off;      /* never past the volume */
        dfs_media_read(device, buf, off, n);
    } else if (dfs_is_ram(device) && ram_words[device] > 0) {
        if (off < 0 || off >= ram_words[device])
            return;
        if (off + n > ram_words[device])
            n = ram_words[device] - off;
        memcpy(buf, (char *)&ram_data[device][off], n);
    } else if (device == DOS_DEV_BIOS && bios_rom != 0) {
        /* the ROM volume: words in the BIOS, read like memory; what lies past the
         * last word stored is zero */
        for (i = 0; i < n; i++)
            ((int *)buf)[i] = (off + i >= 0 && off + i < bios_rom_words) ?
                              ((int *)bios_rom)[8 + off + i] : 0;
    }
    else if (device == DOS_DEV_CART && cart_rom != 0) {
        /* C: from the cartridge's volume, read like memory (cart_rom_words: what lies past is zero) */
        for (i = 0; i < n; i++)
            ((int *)buf)[i] = (off + i >= 0 && off + i < cart_rom_words) ?
                              ((int *)cart_rom)[8 + off + i] : 0;
    }
    /* CART: otherwise is read through cart_data[] */
}

static void dfs_wwrite(int device, char *buf, int off, int n)
{
    if (n <= 0)
        return;
    if (dfs_is_card(device) || (dfs_is_disk(device) && dsk[device] != 0)) {
        if (dfs_layer[device] != 0) {
            if (off < 0 || off >= dfs_lspan[device])
                return;
            if (off + n > dfs_lspan[device])
                n = dfs_lspan[device] - off;
            if ((dfs_is_disk(device) || card_is_connected()) &&
                !dfs_layer[device]->layer_write(device, (int *)buf, off, n))
                dfs_io_error = 1;            /* the card is full */
            return;
        }
        if (off < 0 || off >= dfs_span[device])
            return;
        if (off + n > dfs_span[device])
            n = dfs_span[device] - off;
        dfs_media_write(device, buf, off, n);
        return;
    }
    if (dfs_is_ram(device) && ram_words[device] > 0) {
        if (off < 0 || off >= ram_words[device])
            return;
        if (off + n > ram_words[device])
            n = ram_words[device] - off;
        memcpy((char *)&ram_data[device][off], buf, n);
        return;
    }
    /* CART: and BIOS: are read-only */
}

/* file data, `off` and `n` in units; buf holds one character per word */
static void dfs_read(int device, char *buf, int off, int n)
{
    if (dfs_drv[device] != 0)
        dfs_drv[device]->read(device, (int *)buf, off, n);
    else
        dfs_wread(device, buf, off, n);
}

static void dfs_write(int device, char *buf, int off, int n)
{
    if (dfs_drv[device] != 0)
        dfs_drv[device]->write(device, (int *)buf, off, n);
    else
        dfs_wwrite(device, buf, off, n);
}

/* a layer that keeps written data in memory: store it (the card may be full) */
static void dfs_sync(int device)
{
    if ((dfs_is_card(device) || dfs_is_disk(device)) && dfs_layer[device] != 0 && dfs_layer[device]->layer_sync != 0 &&
        (dfs_is_disk(device) || card_is_connected()) && !dfs_layer[device]->layer_sync(device))
        dfs_io_error = 1;
}

/* The directory is written back whole by many commands, but a command changes one or two entries. A sum of
 * every entry as it is on the device (dfs_dsum, valid while dfs_dsum_ok) lets dfs_write_dir write only the entries
 * that differ: on a compressed or byte-addressed volume the whole directory is a lot of work. */
static int dfs_dsum[DOS_DEVICES][DFS_ENTRIES];
static int dfs_dsum_ok[DOS_DEVICES];

static int dfs_entry_sum(struct dfs_entry *e)
{
    int i, h = 0x811C9DC5, w;

    for (i = 0; i < DOS_MAX_PATH; i++) {
        w = e->path[i];
        h = (h ^ w) * 16777619;
        h ^= (h >> 15) & 0x1FFFF;
        if (w == 0)                           /* what follows the end of the path means nothing */
            break;
    }
    h = (h ^ e->start) * 16777619;
    h = (h ^ e->size) * 16777619;
    return h;
}

/* dfs_dir[device] is what the device holds */
static void dfs_dir_mark(int device)
{
    int i;

    for (i = 0; i < DFS_ENTRIES; i++)
        dfs_dsum[device][i] = dfs_entry_sum(&dfs_dir[device][i]);
    dfs_dsum_ok[device] = 1;
}

static void dfs_write_dir_all(int device)
{
    if (dfs_drv[device] != 0)
        dfs_drv[device]->write_dir(device);
    else
        dfs_wwrite(device, (char *)dfs_dir[device], DFS_DIR_START,
                   DFS_ENTRIES * DFS_ENTRY_WORDS);
}

static void dfs_write_dir(int device)
{
    int i, first = -1, last = -1;

    if (!dfs_dsum_ok[device] ||
        (dfs_drv[device] != 0 && dfs_drv[device]->write_entry == 0)) {
        dfs_write_dir_all(device);
        dfs_dir_mark(device);
        return;
    }
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_entry_sum(&dfs_dir[device][i]) == dfs_dsum[device][i])
            continue;
        if (dfs_drv[device] != 0) {
            dfs_drv[device]->write_entry(device, i);
            dfs_dsum[device][i] = dfs_entry_sum(&dfs_dir[device][i]);
            continue;
        }
        if (first < 0)
            first = i;
        last = i;
    }
    if (first < 0)
        return;
    /* one write from the first changed entry to the last (a host disk answers slowly, or not at all) */
    dfs_wwrite(device, (char *)&dfs_dir[device][first], DFS_DIR_START + first * DFS_ENTRY_WORDS,
               (last - first + 1) * DFS_ENTRY_WORDS);
    for (i = first; i <= last; i++)
        dfs_dsum[device][i] = dfs_entry_sum(&dfs_dir[device][i]);
}

static char *dfs_signature = "V32DOS DISK V1";

/* What the first 20 words of a volume say: DOS_ST_BLANK (all zero),
 * DOS_ST_FOREIGN (another program's), or DOS_ST_READY (ours). */
static int dfs_sig_kind(char *sig)
{
    int i, ended = 0, expected, blank = 1, ours = 1;

    for (i = 0; i < 20; i++) {
        expected = 0;
        if (!ended) {
            expected = dfs_signature[i];
            if (expected == '\0')
                ended = 1;
        }
        if (sig[i] != 0)
            blank = 0;
        if (sig[i] != expected)
            ours = 0;
    }
    if (blank)
        return DOS_ST_BLANK;
    if (!ours)
        return DOS_ST_FOREIGN;
    return DOS_ST_READY;
}

/* forget a device's directory and state */
static void dfs_clear(int device)
{
    int i;

    dfs_dsum_ok[device] = 0;                 /* the device may still hold the old directory */
    for (i = 0; i < DFS_ENTRIES; i++) {
        dfs_dir[device][i].path[0] = '\0';
        dfs_dir[device][i].start = 0;
        dfs_dir[device][i].size = 0;
    }
    dfs_drv[device] = 0;
    dfs_locked[device] = 0;
    if (dfs_layer[device] != 0) {
        dfs_layer[device]->layer_close(device);
        dfs_layer[device] = 0;
        dfs_lspan[device] = 0;
    }
}

/* Read the signature and directory of the volume that device (base and
 * span set) names, and leave a DOS_ST_ state. */
static void dfs_mount_vol(int device)
{
    char sig[20];
    int header[2];
    int kind, words;
    struct dos_driver *lay;

    dfs_clear(device);
    dfs_wread(device, sig, 0, 20);
    kind = dfs_sig_kind(sig);
    if (kind != DOS_ST_READY) {
        dfs_state[device] = kind;
        return;
    }
    dfs_wread(device, (char *)header, 20, 2);
    if (header[0] != DFS_MAGIC) {
        dfs_state[device] = DOS_ST_BLANK;   /* ours, wrong format: start over */
        return;
    }
    if (header[1] == DFS_VERSION_SPACE) {
        /* a compressed volume: with the SPACESAVE driver on, the V32DFS volume
         * inside it is the one that is mounted; without, it is locked */
        lay = dos_driver_for_format(DFS_VERSION_SPACE);
        if (lay == 0) {
            dfs_state[device] = DOS_ST_BLANK;
            return;
        }
        if (!lay->loaded || lay->serves == 0 || !lay->serves(device)) {
            dfs_drv[device] = lay;
            dfs_locked[device] = 1;
            dfs_state[device] = DOS_ST_FOREIGN;
            return;
        }
        words = lay->layer_open(device);
        if (words <= 0) {
            dfs_state[device] = DOS_ST_BLANK;   /* damaged: start over */
            return;
        }
        dfs_layer[device] = lay;
        dfs_lspan[device] = words;
        dfs_wread(device, sig, 0, 20);
        kind = dfs_sig_kind(sig);
        if (kind != DOS_ST_READY) {
            dfs_state[device] = kind == DOS_ST_FOREIGN ? DOS_ST_BLANK : kind;
            return;
        }
        dfs_wread(device, (char *)header, 20, 2);
        if (header[0] != DFS_MAGIC || header[1] == DFS_VERSION_SPACE) {
            dfs_state[device] = DOS_ST_BLANK;
            return;
        }
    }
    if (header[1] != DFS_VERSION) {
        /* another on-card format: some driver's. Usable only while that
         * driver serves the device; until then the volume is "locked" (its
         * directory is read all the same, so that CONFIG.SYS can be
         * fetched from the boot device) */
        dfs_drv[device] = dos_driver_for_format(header[1]);
        if (dfs_drv[device] == 0) {
            dfs_state[device] = DOS_ST_BLANK;   /* nobody's format: start over */
            return;
        }
        dfs_drv[device]->read_dir(device);
        dfs_dir_mark(device);
        /* the ROM disk is read-only, and read with the boot reader: no driver needed */
        if (device == DOS_DEV_BIOS || (device == DOS_DEV_CART && cart_rom != 0) ||
            (dfs_drv[device]->loaded && dfs_drv[device]->serves(device))) {
            dfs_state[device] = DOS_ST_READY;
        } else {
            dfs_locked[device] = 1;
            dfs_state[device] = DOS_ST_FOREIGN;
        }
        return;
    }
    dfs_wread(device, (char *)dfs_dir[device], DFS_DIR_START,
              DFS_ENTRIES * DFS_ENTRY_WORDS);
    dfs_dir_mark(device);
    dfs_state[device] = DOS_ST_READY;
}

/* Is the card partitioned? If so the boot sector's first BOOT_HEADER words
 * are left in bs[] and its size in words in *bootsz. The test is the card
 * header (ours, magic, version 4), a sane pointer and the boot sector's
 * magic. -1: the header says "partitioned" but the sector is bad. */
static int card_read_boot(int *bs, int *bootsz)
{
    char sig[20];
    int hdr[4];

    if (!card_is_connected())
        return 0;
    card_read_data(sig, 0, 20);
    if (dfs_sig_kind(sig) != DOS_ST_READY)
        return 0;
    card_read_data((char *)hdr, 20, 4);
    if (hdr[0] != DFS_MAGIC || hdr[1] != DFS_VERSION_PART)
        return 0;
    if (hdr[2] != BOOT_START || hdr[3] < BOOT_HEADER || hdr[3] > BOOT_AREA)
        return -1;
    card_read_data((char *)bs, hdr[2], BOOT_HEADER);
    if (bs[0] != BOOT_MAGIC)
        return -1;
    *bootsz = hdr[3];
    return 1;
}

#include "mod/partok.h"

/* Read the memory card's layout and mount its volumes: a plain card is one
 * volume, MEM:, the whole card (less the v32dev mailbox at its end); a
 * partitioned one has up to eight type-1 entries of its 16-entry table, in
 * table order: MEM:, MEM2: ... MEM8:. Called at boot, by FDISK to pick up a card
 * inserted meanwhile, and when a driver changes what the volumes are. */
static void dfs_mount_card(void)
{
    int bs[BOOT_HEADER];
    int bootsz, kind, p, k, d;
    int *e;

    card_parted = 0;
    for (d = 0; d < DOS_DEVICES; d++) {
        if (!dfs_is_card(d))
            continue;
        dfs_clear(d);
        dfs_state[d] = DOS_ST_ABSENT;
        dfs_base[d] = 0;
        dfs_span[d] = 0;
    }
    if (!card_is_connected()) {
        dfs_state[DOS_DEV_MEM] = DOS_ST_NOCARD;
        dfs_span[DOS_DEV_MEM] = CARD_USABLE;
        return;
    }
    kind = card_read_boot(bs, &bootsz);
    if (kind == 0) {
        dfs_span[DOS_DEV_MEM] = CARD_USABLE;       /* one volume: the card */
        dfs_mount_vol(DOS_DEV_MEM);
        return;
    }
    card_parted = 1;
    if (kind < 0) {                 /* partitioned, but the table is damaged */
        dfs_state[DOS_DEV_MEM] = DOS_ST_FOREIGN;
        return;
    }
    k = 0;
    for (p = 0; p < BOOT_PARTS; p++) {
        e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS;
        if (!part_mountable(bs, bootsz, p, CARD_USABLE))
            continue;
        if (k >= DOS_VOLUMES)
            break;                 /* the rest wait for a dynamic device table */
        d = DOS_VOL_DEV(k);
        k++;
        dfs_base[d] = e[1];
        dfs_span[d] = e[2];
        dfs_mount_vol(d);
    }
}

/* Mount the volume on DISK: `device` (a disk is registered there). 1; or 0 when the disk did not
 * answer: nothing is mounted (a read that fails reads zeros, and a volume of zeros is "blank", which
 * the first write would format over the host's image: so a failed mount leaves the device absent). */
static int dfs_mount_disk(int device)
{
    dfs_io_error = 0;
    dfs_mount_vol(device);
    if (dfs_io_error) {
        dfs_io_error = 0;
        dfs_clear(device);
        dfs_state[device] = DOS_ST_ABSENT;
        dos_errno = DOS_ERR_IO;
        return 0;
    }
    return 1;
}

/* (Re)mount a device. The volumes of the card are mounted together. */
static void dfs_mount(int device)
{
    if (dfs_is_card(device)) {
        dfs_mount_card();
        return;
    }
    if (dfs_is_disk(device) && dsk[device] != 0) {
        dfs_mount_disk(device);
        return;
    }
    dfs_clear(device);
    dfs_state[device] = DOS_ST_ABSENT;
}

static void dfs_format(int device)
{
    char sig[20];
    int header[4];
    int i, ended, want, words;
    struct dos_driver *lay;

    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS) {
        dos_errno = DOS_ERR_RDONLY;
        return;
    }
    if (!dfs_is_ram(device) && !dfs_is_card(device) && !dfs_is_disk(device)) {
        dos_errno = DOS_ERR_ABSENT;
        return;
    }
    if (dfs_is_disk(device) && dsk[device] == 0) {
        dos_errno = DOS_ERR_ABSENT;          /* no disk behind that name */
        return;
    }
    if (dfs_is_disk(device) && dsk[device]->readonly) {
        dos_errno = DOS_ERR_RDONLY;
        return;
    }
    if (dfs_is_ram(device) && ram_words[device] <= 0) {
        dos_errno = DOS_ERR_ABSENT;          /* no such RAM disk (made yet) */
        return;
    }
    if (dfs_is_card(device) && !card_is_connected()) {
        dfs_state[device] = DOS_ST_NOCARD;
        dos_errno = DOS_ERR_NOCARD;
        return;
    }
    if (dfs_is_card(device) && dfs_span[device] <= 0) {
        dos_errno = DOS_ERR_ABSENT;          /* no such volume on this card */
        return;
    }
    /* word- or byte-addressed? FORMAT /W and /B decide; otherwise a RAM disk
     * a driver serves is formatted its way, and a card volume keeps the
     * addressing it has (a blank one is word-addressed) */
    if (dfs_is_ram(device))
        dfs_drv[device] = dos_driver_serving(device);
    else if (dfs_drv[device] != 0 && dfs_drv[device]->loaded &&
             dfs_drv[device]->serves != 0 && dfs_drv[device]->serves(device))
        ;                                /* a card volume stays as it was made */
    else
        dfs_drv[device] = 0;             /* ...a new one is word-addressed */
    if (dfs_format_mode == 0)
        dfs_drv[device] = 0;
    else if (dfs_format_mode == 1) {
        dfs_drv[device] = dos_driver_serving(device);
        if (dfs_drv[device] == 0) {
            dos_errno = DOS_ERR_BADMODE;
            return;
        }
    }
    dfs_locked[device] = 0;
    ended = 0;
    for (i = 0; i < 20; i++) {
        sig[i] = 0;
        if (!ended) {
            sig[i] = dfs_signature[i];
            if (dfs_signature[i] == '\0')
                ended = 1;
        }
    }
    header[0] = DFS_MAGIC;
    header[1] = DFS_VERSION_SPACE;
    header[2] = 0;
    header[3] = 0;
    /* compressed? FORMAT /Sn makes the container (and it is formatted anew
     * inside), /S0 drops it, and without either an existing one is kept */
    want = dfs_format_space;
    if (!dfs_is_card(device) && !dfs_is_disk(device)) {
        if (want > 0) {
            dos_errno = DOS_ERR_BADMODE;
            return;
        }
        want = 0;
    }
    if (want < 0)
        want = dfs_layer[device] != 0 ? -1 : 0;
    if (want != -1) {
        if (dfs_layer[device] != 0) {
            dfs_layer[device]->layer_close(device);
            dfs_layer[device] = 0;
            dfs_lspan[device] = 0;
        }
        if (want > 0) {
            lay = dos_driver_for_format(DFS_VERSION_SPACE);
            if (lay == 0 || !lay->loaded || lay->layer_make == 0 ||
                lay->serves == 0 || !lay->serves(device)) {
                dos_errno = DOS_ERR_BADMODE;
                return;
            }
            dfs_wwrite(device, sig, 0, 20);
            dfs_wwrite(device, (char *)header, 20, 4);
            if (!lay->layer_make(device, want) ||
                (words = lay->layer_open(device)) <= 0) {
                dos_errno = DOS_ERR_DISKFULL;
                dfs_state[device] = DOS_ST_BLANK;
                return;
            }
            dfs_layer[device] = lay;
            dfs_lspan[device] = words;
        }
    }
    header[1] = DFS_VERSION;
    header[2] = 0;                   /* no boot sector: this is a volume */
    header[3] = 0;
    if (dfs_drv[device] != 0)
        header[1] = dfs_drv[device]->format;
    dfs_dsum_ok[device] = 0;         /* the media holds something else (a container, an older volume): write all of the directory */
    for (i = 0; i < DFS_ENTRIES; i++) {
        dfs_dir[device][i].path[0] = '\0';
        dfs_dir[device][i].start = 0;
        dfs_dir[device][i].size = 0;
    }
    dfs_wwrite(device, sig, 0, 20);
    dfs_wwrite(device, (char *)header, 20, 4);
    dfs_write_dir(device);
    dfs_state[device] = DOS_ST_READY;
    dos_cwd[device][0] = '\0';
}

#define NIX_BLANK 1024                /* words cleared at the start of a new v32nix volume (boot block, super block, log header) */

/* clear n words of the card from word `at` */
static void card_clear(int at, int n)
{
    int z[256], i, w;

    for (i = 0; i < 256; i++)
        z[i] = 0;
    for (w = 0; w < n; w += 256)
        card_write_data((char *)z, at + w, 256);
}

/* Check the sizes a partition call is given (card or host disk): entry i is a volume of size[i] words (0: an
 * equal share, else at least PART_MIN) or, with mode[i] 2, a boot image area of size[i] words (at least
 * PART_BOOT_MIN, at most one, and the layout needs a volume too) or, with mode[i] 3, a v32nix volume (sized like a
 * volume, but not a V32DFS one). *fixed is the words the sized ones take, *autos how many equal shares there are,
 * *vols the V32DFS volumes (a layout needs one of them or a v32nix volume). 1 if all is right. */
static int part_sizes_ok(int count, int *size, int *mode, int *fixed, int *autos, int *vols)
{
    int i, len, areas = 0, nix = 0;

    *fixed = 0;
    *autos = 0;
    *vols = 0;
    for (i = 0; i < count; i++) {
        len = size == NULL ? 0 : size[i];
        if (mode != NULL && mode[i] == 2) {
            if (len < PART_BOOT_MIN)
                return 0;
            areas++;
            *fixed += len;
            continue;
        }
        if (mode != NULL && mode[i] == 3)
            nix++;
        else
            (*vols)++;
        if (len == 0)
            (*autos)++;
        else if (len < PART_MIN)
            return 0;
        else
            *fixed += len;
    }
    return areas <= 1 && *vols + nix >= 1;
}

/* Lay the memory card out again and format the volumes. count 0: one plain
 * volume, the whole card (less the v32dev mailbox), no boot area, no
 * settings; 1..DOS_VOLUMES: a settings block, a boot sector and that many
 * volumes (MEM:, MEM2:...), size[i] words each, or 0 for an equal share of
 * what the sized ones leave (size NULL: all equal); the v32dev mailbox is
 * entered in the table as type 2. A boot image and the settings already on
 * the card stay; everything else on the card is lost. 1 if done, else 0 and
 * dos_errno. The v32dev mailbox at the end of the card is never touched.
 * mode[i] is the volume's addressing: 1 byte (the driver must be on), else word
 * (mode NULL: all word). */
static int card_partition(int count, int *size, int *mode)
{
    char sig[20];
    int hdr[4];
    int bs[BOOT_HEADER];
    int *sec;
    int *e;
    int bootsz = 0, i, ended, each, d, kind, fixed, autos, at, len, k, vols;

    if (!card_is_connected()) {
        dos_errno = DOS_ERR_NOCARD;
        return 0;
    }
    if (count < 0 || count > DOS_VOLUMES) {
        dos_errno = DOS_ERR_BADMODE;
        return 0;
    }
    if (count == 0) {
        /* the plain layout: forget the partitions, format the whole card */
        card_parted = 0;
        for (d = 0; d < DOS_DEVICES; d++) {
            if (!dfs_is_card(d))
                continue;
            dfs_clear(d);
            dfs_state[d] = DOS_ST_ABSENT;
            dfs_base[d] = 0;
            dfs_span[d] = 0;
        }
        dfs_span[DOS_DEV_MEM] = CARD_USABLE;
        dfs_format_mode = (mode != NULL && mode[0] == 1) ? 1 : 0;
        dfs_format(DOS_DEV_MEM);
        dfs_format_mode = -1;
        return dfs_state[DOS_DEV_MEM] == DOS_ST_READY;
    }
    /* the sizes: what is asked for, and what is left for the equal shares (a boot image area, mode 2, has a size) */
    if (!part_sizes_ok(count, size, mode, &fixed, &autos, &vols)) {
        dos_errno = DOS_ERR_BADMODE;
        return 0;
    }
    each = 0;
    if (autos > 0)
        each = (CARD_USABLE - PART_FIRST - fixed) / autos;
    if (fixed > CARD_USABLE - PART_FIRST || (autos > 0 && each < PART_MIN)) {
        dos_errno = DOS_ERR_DISKFULL;
        return 0;
    }
    /* keep the boot sector there is */
    sec = (int *)malloc(BOOT_AREA);
    if (sec == NULL) {
        dos_errno = DOS_ERR_DISKFULL;
        return 0;
    }
    for (i = 0; i < BOOT_AREA; i++)
        sec[i] = 0;
    kind = card_read_boot(bs, &bootsz);
    if (kind > 0)
        card_read_data((char *)sec, BOOT_START, bootsz);
    else
        bootsz = BOOT_HEADER;
    sec[0] = BOOT_MAGIC;
    if (kind <= 0 || sec[1] == 0)
        sec[1] = BOOT_FIXED;
    if (kind <= 0)
        for (i = 2; i < BOOT_HEADER; i++)
            sec[i] = 0;
    for (i = 0; i < BOOT_PARTS * BOOT_PART_WORDS; i++)
        sec[BOOT_PART_AT + i] = 0;
    at = PART_FIRST;
    for (i = 0; i < count; i++) {
        len = (size == NULL || size[i] == 0) ? each : size[i];
        e = sec + BOOT_PART_AT + i * BOOT_PART_WORDS;
        e[0] = (mode != NULL && mode[i] == 2) ? PART_BOOT : (mode != NULL && mode[i] == 3) ? PART_NIX : PART_DFS;
        e[1] = at;
        e[2] = len;
        at += len;
    }
    e = sec + BOOT_PART_AT + count * BOOT_PART_WORDS;
    e[0] = PART_V32DEV;
    e[1] = CARD_USABLE;
    e[2] = CARD_V32DEV;
    ended = 0;
    for (i = 0; i < 20; i++) {
        sig[i] = 0;
        if (!ended) {
            sig[i] = dfs_signature[i];
            if (dfs_signature[i] == '\0')
                ended = 1;
        }
    }
    hdr[0] = DFS_MAGIC;
    hdr[1] = DFS_VERSION_PART;
    hdr[2] = BOOT_START;
    hdr[3] = bootsz;
    if (kind <= 0) {                       /* the settings: none yet */
        for (i = 0; i < SET_WORDS; i++)
            bs[i] = 0;
        card_write_data((char *)bs, SET_START, SET_WORDS);
    }
    card_write_data(sig, 0, 20);
    card_write_data((char *)hdr, 20, 4);
    card_write_data((char *)sec, BOOT_START, bootsz);
    for (i = 0; i < count; i++) {          /* a boot image area starts empty (what the BIOS finds there is stale) */
        e = sec + BOOT_PART_AT + i * BOOT_PART_WORDS;
        if (e[0] == PART_BOOT) {
            hdr[0] = hdr[1] = hdr[2] = hdr[3] = 0;
            card_write_data((char *)hdr, e[1], 4);
            card_write_data((char *)hdr, e[1] + 4, 4);
        }
        if (e[0] == PART_NIX)               /* a v32nix volume starts blank: its super block must not be a stale one */
            card_clear(e[1], NIX_BLANK);
    }
    free(sec);
    dfs_mount_card();                      /* assigns MEM:, MEM2:... */
    k = 0;
    for (i = 0; i < count; i++) {
        if (mode != NULL && (mode[i] == 2 || mode[i] == 3))
            continue;                      /* not a V32DFS volume */
        d = DOS_VOL_DEV(k);
        k++;
        dfs_format_mode = (mode != NULL && mode[i] == 1) ? 1 : 0;
        dfs_format(d);
        dfs_format_mode = -1;
        if (dfs_state[d] != DOS_ST_READY)
            return 0;
    }
    return 1;
}

/* ---- the cartridge: the install disk, baked into the ROM ----------------- */

#define DOS_CART_FILES 9               /* the files in the root */

static char *cart_names[DOS_CART_FILES] = {
    "README.TXT",
    "HELP.TXT",
    "CONFIG.SYS",
    "AUTOEXEC.BAT",
    "BYTEADDR.SYS",
    "COMMAND.COM",
    "BYTEADDR.TXT",
    "SPACESAVE.SYS",
    "V32DEV.SYS"
};

/* ...and C:\DOS\*.COM, one command each (cmdtab.c) */
static char *cart_command =
    "V32COM SHELL\n";

static char *cart_readme =
    "V32DOS 1.1 -- a DOS for the Vircon32 fantasy console\n"
    "\n"
    "DEVICES\n"
    "  M: (MEM:, MEMCARD:)  the memory card, kept between sessions\n"
    "  MEM2: ... MEM8:      more volumes of a partitioned card (FDISK, P)\n"
    "  R: (RAM:)            the RAM disk, emptied at power off\n"
    "  C: (CART:)           this install disk, read-only\n"
    "  B: (BIOS:)           the BIOS ROM disk (with V32BIOS), read-only\n"
    "  D: (DISK:)           a host disk: DISK2: .. DISK8: too (V32DEV.SYS)\n"
    "\n"
    "GETTING STARTED\n"
    "  1. Insert a memory card.\n"
    "  2. Run FDISK and prepare MEM: (this erases the card).\n"
    "  3. Copy the starter files onto it:\n"
    "       COPY C:\\AUTOEXEC.BAT MEM:\n"
    "       COPY C:\\CONFIG.SYS MEM:\n"
    "  4. Edit them to taste:  EDIT MEM:\\AUTOEXEC.BAT\n"
    "  5. Restart. V32DOS now boots from MEM:.\n"
    "\n"
    "BYTE ADDRESSING\n"
    "  CONFIG.SYS is read at every boot. With the line\n"
    "       DEVICE=BYTEADDR.SYS\n"
    "  in it, RAM disks are made four bytes to a word, four times the room,\n"
    "  and FORMAT MEM2: /B (or the B answer of FDISK's P) makes such a\n"
    "  volume of the card; a volume keeps the addressing it has. Read\n"
    "  C:\\BYTEADDR.TXT.\n"
    "\n"
    "COMPRESSED VOLUMES\n"
    "  DEVICE=SPACESAVE.SYS (see the REM in C:\\CONFIG.SYS) lets a volume of\n"
    "  the card be compressed, 2 to 6 times: FORMAT MEM2: /S4. The volume\n"
    "  you boot from cannot be. SPACESAVE shows how they are doing.\n"
    "\n"
    "Without a formatted card in the slot V32DOS boots from CART:\n"
    "and runs the AUTOEXEC.BAT found here.\n"
    "\n"
    "COMMANDS ARE FILES\n"
    "  C:\\COMMAND.COM is the command interpreter, and each command is a\n"
    "  small file in C:\\DOS (DIR C:\\DOS). Typing a name looks for NAME.COM\n"
    "  and then NAME.BAT in the current directory, then along PATH (see\n"
    "  PATH; the default is M:\\DOS;C:\\DOS). A file of your own on the card\n"
    "  in M:\\DOS comes before the one here, and CONFIG.SYS can name another\n"
    "  interpreter with SHELL=.\n"
    "\n"
    "Type HELP for the command list.\n";

static char *cart_helptxt =
    "V32DOS 1.1 command reference\n"
    "\n"
    "CLS     Clear the screen\n"
    "DIR     List a directory:  DIR RAM:  DIR \\NOTES  DIR *.TXT\n"
    "CD      Show or change directory:  CD \\NOTES\n"
    "MD      Create a directory:  MD \\NOTES\n"
    "RD      Remove an empty directory\n"
    "TYPE    Show a text file:  TYPE README.TXT\n"
    "EDIT    Edit a text file:  EDIT MEM:\\NOTES.TXT\n"
    "COPY    Copy files:  COPY C:\\README.TXT MEM:   COPY *.BAS R:\n"
    "MOVE    Move or rename files:  MOVE GORILLA.BAS ..\n"
    "DEL     Delete files (wildcards allowed)\n"
    "REN     Rename files:  REN old new   REN *.BAS *.BAK\n"
    "FREE    Show free space on the current device\n"
    "CHKDSK  Check a volume (CHKDSK /F fixes what it can)\n"
    "DEFRAG  Gather the files of a volume so the free space is one run\n"
    "TREE    Show the directory structure:  TREE [path] [/F]\n"
    "FC      Compare two files:  FC A.TXT B.TXT   FC /B A.COM B.COM\n"
    "XCOPY   Copy a directory tree:  XCOPY \\NOTES R:\\ /S /E /Y\n"
    "FORMAT  Prepare a device:  FORMAT MEM:\n"
    "FDISK   Show the devices, prepare MEM: or RAM:, partition the card (P)\n"
    "SYS     Install a boot image in the card's boot sector:  SYS file | SYS /R\n"
    "BYTEADDR  Show or turn on byte addressing:  BYTEADDR ON\n"
    "V32DEV  Look for host disks (DISK:) on the card's v32dev mailbox\n"
    "DATE    Show the current date\n"
    "TIME    Show the current time\n"
    "ECHO    Print text\n"
    "KBD     Show or set the keyboard's gamepad port\n"
    "VER     Show the V32DOS version\n"
    "PATH    Show or set the directories searched for commands\n"
    "PROMPT  Change the prompt:  PROMPT $N$G   PROMPT alone: $P$G\n"
    "EXIT    Restart the cartridge\n"
    "\n"
    "Every command but CD, PATH, SET, PROMPT and EXIT is a file in C:\\DOS (DIR C:\\DOS).\n"
    "A device name typed alone switches devices.\n"
    "Up/Down recall commands, Left/Right edit the line, Tab completes a name.\n";

static char *cart_configsys =
    "REM V32DOS configuration, read at every boot from the boot device.\n"
    "REM Copy this file to MEM:\\ and edit it there.\n"
    "REM\n"
    "REM DEVICE=<device>: names the default device after boot:\n"
    "DEVICE=MEM:\n"
    "REM\n"
    "REM SHELL=<file> names the command interpreter (default COMMAND.COM).\n"
    "REM\n"
    "REM DEVICE=V32DEV.SYS makes a DISK: (D:) of every block channel of the v32dev\n"
    "REM mailbox in the card's last 16384 words: a file of the host computer (see\n"
    "REM docs/V32DEV.md). It costs nothing when there is no mailbox.\n"
    "REM\n"
    "REM DEVICE=BYTEADDR.SYS turns on byte addressing: volumes of four bytes\n"
    "REM to a word, four times the room (FORMAT /B makes one; RAM disks are\n"
    "REM made so). Add /MEM or /RAM to serve only one of them. See\n"
    "REM C:\\BYTEADDR.TXT.\n"
    "DEVICE=BYTEADDR.SYS\n"
    "REM\n"
    "REM DEVICE=SPACESAVE.SYS lets V32DOS use compressed volumes of the\n"
    "REM memory card (FORMAT MEM2: /S makes one; not the boot volume).\n"
    "REM DEVICE=SPACESAVE.SYS\n";

/* BYTEADDR.SYS is a real driver file on the install disk: a loadable module
 * (mod/byteaddr.c, built by tools/v32mod, baked in as mod/modfiles.h). What
 * CONFIG.SYS's DEVICE= line does is load it from here and switch it on.
 * This file is its manual. */
static char *cart_byteaddr =
    "BYTEADDR.SYS -- byte addressing for V32DOS\n"
    "\n"
    "A Vircon32 memory card and the RAM are made of 32-bit words, and V32DOS\n"
    "stores one character per word: three bytes in four are wasted. This\n"
    "driver stores four characters to a word instead (V32DFS version 2), and\n"
    "addresses files by the byte, so a card holds four times as much.\n"
    "\n"
    "USE\n"
    "  In CONFIG.SYS, on the boot device:\n"
    "       DEVICE=BYTEADDR.SYS            the card and the RAM disks\n"
    "       DEVICE=BYTEADDR.SYS /MEM       only the card (its byte-addressed volumes)\n"
    "       DEVICE=BYTEADDR.SYS /RAM       only the RAM disks\n"
    "  or, at the prompt:   BYTEADDR ON [/MEM] [/RAM]\n"
    "\n"
    "  With the driver on, a RAM disk is made byte-addressed, and\n"
    "       FORMAT MEM2: /B    makes a byte-addressed volume of the card\n"
    "       FORMAT MEM2: /W    a word-addressed one, readable without the driver\n"
    "  A card volume otherwise keeps the addressing it has (a blank one is\n"
    "  word-addressed). Each volume has its own: MEM: can be word-addressed\n"
    "  while MEM2: is byte-addressed. FDISK's P asks for each volume.\n"
    "\n"
    "NOTES\n"
    "  - A volume prepared before keeps its format and keeps working. To\n"
    "    convert one: COPY its files to RAM:, FORMAT it, COPY them back.\n"
    "  - A byte-addressed card is locked while the driver is off. CONFIG.SYS\n"
    "    can still be read from it, to find the DEVICE= line.\n"
    "  - Files hold bytes (0-255). Characters above that are stored mod 256.\n"
    "  - Sizes, FREE and DIR then count bytes, not words.\n"
    "\n"
    "THE FILE\n"
    "  C:\\BYTEADDR.SYS is a real driver: a program module that V32DOS reads\n"
    "  into memory, relocates and runs when DEVICE= or BYTEADDR asks for it.\n"
    "  A bare name is looked for in the root of the boot device, then on C:\\\n"
    "  and C:\\DOS. A byte-addressed card cannot be read before the driver is\n"
    "  in, so keep the driver on C: (or a word-addressed volume); the card's\n"
    "  CONFIG.SYS can still be read, and may say DEVICE=C:\\BYTEADDR.SYS.\n";

static char *cart_autoexec =
    "ECHO V32DOS booted from CART: (no formatted memory card).\n"
    "SETUP /P\n"
    "ECHO See C:\\README.TXT for the full story.\n"
    "DATE\n"
    "TIME\n";

/* the file contents: the files of the root, then the command stubs */
#define DOS_CART_GAMES 1               /* story files after the programs: \GAMES\ZORK1.Z3 (mod/gamefiles.h) */
#define DOS_CART_CC (4 + 8 + 24)      /* the C compiler after those (mod/ccfiles.h): \DOS\CC.BAT, \DOS\V32AS.BAT, \CC\CC.COM,
                                        * \CC\V32AS.COM, at most 8 samples (\CC\*.C) and at most 24 headers (\INC\*.H) */
/* CC.COM is 734 K bytes, more than a word-addressed volume holds: it is kept out of \DOS so that COPY C:\DOS\*.COM and SETUP
 * go on taking the commands that fit, and \DOS has this one line to start it */
static char *cart_ccbat = "@C:\\CC\\CC.COM %*\n";
static char *cart_vasbat = "@C:\\CC\\V32AS.COM %*\n";
#define DOS_CART_ALL (DOS_CART_FILES + DOS_STUBS + DOS_PROGS + DOS_CART_GAMES + DOS_CART_CC)
static char *cart_data[DOS_CART_ALL];
/* 1: cart_data[i] is a binary file packed as printable characters (a module,
 * from mod/modfiles.h: five characters to a 32-bit word, base 85), which
 * cart_decode unpacks when the file is opened */
static int cart_packed[DOS_CART_ALL];

/* The bytes of a packed file, one per word, in a malloc'd block of `size`
 * words; NULL when memory is short. The alphabet is the characters 35..121
 * except '?' and '\' (see tools/v32mod.c); a word is its 5 digits, most
 * significant first, and its bytes go out low first. Arithmetic wraps
 * modulo 2^32, which is what makes five digits enough.
 *
 * Loading a module from the cart is mostly this loop (a quarter of a BASIC
 * run), so it is written for speed: the digit values come from a table
 * (cart_digit, made on first use), the five digits and the four bytes are
 * unrolled, and only the last, partial word looks at `size`. The result is
 * byte for byte what the one-digit-at-a-time version made. */
static int cart_digit[128];
static int cart_digit_ready = 0;

static int *cart_decode(char *enc, int size)
{
    int *buf, *o, *tab;
    char *e;
    int w, k, c, d, v, nwords, full;

    buf = (int *)malloc(size > 0 ? size : 1);
    if (buf == NULL)
        return NULL;
    tab = cart_digit;
    if (!cart_digit_ready) {
        for (c = 0; c < 128; c++)
            tab[c] = 0;
        for (c = 35; c <= 121; c++)
            if (c != '?' && c != '\\') {
                d = c - 35;
                if (c > 63)
                    d--;
                if (c > 92)
                    d--;
                tab[c] = d;
            }
        cart_digit_ready = 1;
    }
    nwords = (size + 3) / 4;
    full = size / 4;                    /* words whose four bytes all count */
    e = enc;
    o = buf;
    for (w = 0; w < full; w++) {
        v = tab[e[0]];
        v = v * 85 + tab[e[1]];
        v = v * 85 + tab[e[2]];
        v = v * 85 + tab[e[3]];
        v = v * 85 + tab[e[4]];
        e += 5;
        o[0] = v & 255;
        o[1] = (v >> 8) & 255;
        o[2] = (v >> 16) & 255;
        o[3] = (v >> 24) & 255;
        o += 4;
    }
    if (full < nwords) {                /* the last word has fewer than four bytes */
        v = tab[e[0]];
        v = v * 85 + tab[e[1]];
        v = v * 85 + tab[e[2]];
        v = v * 85 + tab[e[3]];
        v = v * 85 + tab[e[4]];
        for (k = 0; k < size - full * 4; k++)
            o[k] = (v >> (8 * k)) & 255;
    }
    return buf;
}

static int dos_in_bios(void);

/* The kernel inside V32BIOS has no files of its own to show as C:. When a cartridge is in, and V32DOS's cartridge
 * ends with a data volume (tools/mkcartvol.sh), that volume is C:. The last two words of the program ROM say so:
 * the block's length ("V32R" header, volume, these two), and "V32C". Returns 1 when C: was mounted from it. */
static int cart_port_connected(void)
{
    asm { "in R0, CAR_Connected" }
}

static int cart_port_size(void)
{
    asm { "in R0, CAR_ProgramROMSize" }
}

static int dfs_mount_cartrom(void)
{
    int size, len, *rom;

    cart_rom = 0;
    cart_rom_words = 0;
    if (!dos_in_bios() || !cart_port_connected())
        return 0;
    size = cart_port_size();
    if (size < 64 || size > 0x08000000)
        return 0;
    if (((int *)0x20000000)[size - 1] != 0x43323356)      /* "V32C" */
        return 0;
    len = ((int *)0x20000000)[size - 2];
    if (len < 8 + DFS_DATA_START + 2 || len > size)
        return 0;
    rom = (int *)0x20000000 + (size - len);
    if (rom[0] != DOS_BIOSVOL_MAGIC || rom[1] != 2 || rom[2] != len - 10)
        return 0;
    cart_rom = (int)rom;
    cart_rom_words = rom[2];
    dfs_mount_vol(DOS_DEV_CART);
    if (dfs_state[DOS_DEV_CART] != DOS_ST_READY) {
        cart_rom = 0;
        cart_rom_words = 0;
        return 0;
    }
    return 1;
}

/* Build CART:'s directory in RAM from the baked-in tables. */
static void dfs_mount_cart(void)
{
    int i, n, k;

    if (dfs_mount_cartrom())
        return;

    cart_data[0] = cart_readme;
    cart_data[1] = cart_helptxt;
    cart_data[2] = cart_configsys;
    cart_data[3] = cart_autoexec;
    for (i = 0; i < DOS_CART_ALL; i++)
        cart_packed[i] = 0;
    cart_data[4] = modfile_byteaddr;          /* a binary file */
    cart_packed[4] = 1;
    cart_data[5] = cart_command;
    cart_data[6] = cart_byteaddr;
    cart_data[7] = modfile_spacesave;         /* a binary file */
    cart_packed[7] = 1;
    cart_data[8] = modfile_v32dev;
    cart_packed[8] = 1;
    stub_make();

    for (i = 0; i < DFS_ENTRIES; i++) {
        dfs_dir[DOS_DEV_CART][i].path[0] = '\0';
        dfs_dir[DOS_DEV_CART][i].start = 0;
        dfs_dir[DOS_DEV_CART][i].size = 0;
    }
    n = 0;
    for (i = 0; i < DOS_CART_FILES; i++) {
        /* the kernel inside V32BIOS has no modules: no entry for a module file of size 0 */
        if ((i == 4 && MODFILE_BYTEADDR_SIZE == 0) || (i == 7 && MODFILE_SPACESAVE_SIZE == 0) ||
            (i == 8 && MODFILE_V32DEV_SIZE == 0))
            continue;
        dfs_dir[DOS_DEV_CART][n].path[0] = '\\';
        scopy(dfs_dir[DOS_DEV_CART][n].path + 1, cart_names[i]);
        dfs_dir[DOS_DEV_CART][n].start = i;   /* cart_data[] index */
        dfs_dir[DOS_DEV_CART][n].size = slen(cart_data[i]);
        if (i == 4)                         /* the module is not text */
            dfs_dir[DOS_DEV_CART][n].size = MODFILE_BYTEADDR_SIZE;
        if (i == 7)
            dfs_dir[DOS_DEV_CART][n].size = MODFILE_SPACESAVE_SIZE;
        if (i == 8)
            dfs_dir[DOS_DEV_CART][n].size = MODFILE_V32DEV_SIZE;
        n++;
    }
    /* the directory C:\DOS and the command stubs in it */
    scopy(dfs_dir[DOS_DEV_CART][n].path, "\\DOS");
    dfs_dir[DOS_DEV_CART][n].start = 0;
    dfs_dir[DOS_DEV_CART][n].size = -1;
    n++;
    for (i = 0; i < DOS_STUBS; i++) {
        cart_data[DOS_CART_FILES + i] = stub_text[i];
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\DOS\\");
        sappend(dfs_dir[DOS_DEV_CART][n].path, stub_file[i]);
        dfs_dir[DOS_DEV_CART][n].start = DOS_CART_FILES + i;   /* cart_data[] */
        dfs_dir[DOS_DEV_CART][n].size = slen(stub_text[i]);
        n++;
    }
    for (i = 0; i < DOS_PROGS; i++) {       /* ...and the program modules */
        if (prog_size[i] == 0)
            continue;                       /* (none in the kernel inside V32BIOS) */
        cart_data[DOS_CART_FILES + DOS_STUBS + i] = prog_data[i];
        cart_packed[DOS_CART_FILES + DOS_STUBS + i] = 1;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\DOS\\");
        sappend(dfs_dir[DOS_DEV_CART][n].path, prog_file[i]);
        dfs_dir[DOS_DEV_CART][n].start = DOS_CART_FILES + DOS_STUBS + i;
        dfs_dir[DOS_DEV_CART][n].size = prog_size[i];
        n++;
    }
    if (GAME_ZORK1_SIZE > 0) {              /* ...and the story file, when make games baked it in */
        cart_data[DOS_CART_FILES + DOS_STUBS + DOS_PROGS] = game_zork1;
        cart_packed[DOS_CART_FILES + DOS_STUBS + DOS_PROGS] = 1;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\GAMES");
        dfs_dir[DOS_DEV_CART][n].start = 0;
        dfs_dir[DOS_DEV_CART][n].size = -1;
        n++;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\GAMES\\ZORK1.Z3");
        dfs_dir[DOS_DEV_CART][n].start = DOS_CART_FILES + DOS_STUBS + DOS_PROGS;
        dfs_dir[DOS_DEV_CART][n].size = GAME_ZORK1_SIZE;
        n++;
    }
    if (CCFILE_CC_SIZE > 0) {               /* ...and the C compiler, the assembler V32AS and the headers a program includes (make cc) */
        i = DOS_CART_FILES + DOS_STUBS + DOS_PROGS + DOS_CART_GAMES;
        cart_data[i] = ccfile_cc;
        cart_data[i + 1] = ccfile_vas;
        cart_packed[i] = cart_packed[i + 1] = 1;
        cart_data[i + 2] = cart_ccbat;
        cart_data[i + 3] = cart_vasbat;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\DOS\\CC.BAT");
        dfs_dir[DOS_DEV_CART][n].start = i + 2;
        dfs_dir[DOS_DEV_CART][n].size = slen(cart_ccbat);
        n++;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\DOS\\V32AS.BAT");
        dfs_dir[DOS_DEV_CART][n].start = i + 3;
        dfs_dir[DOS_DEV_CART][n].size = slen(cart_vasbat);
        n++;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\CC");
        dfs_dir[DOS_DEV_CART][n].start = 0;
        dfs_dir[DOS_DEV_CART][n].size = -1;
        n++;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\CC\\CC.COM");
        dfs_dir[DOS_DEV_CART][n].start = i;
        dfs_dir[DOS_DEV_CART][n].size = CCFILE_CC_SIZE;
        n++;
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\CC\\V32AS.COM");
        dfs_dir[DOS_DEV_CART][n].start = i + 1;
        dfs_dir[DOS_DEV_CART][n].size = CCFILE_VAS_SIZE;
        n++;
        ccsample_init();
        for (k = 0; k < CCFILE_SAMPLES && k < 8; k++) {     /* the samples: C:\\CC\\HELLO.C ... */
            cart_data[i + 4 + k] = ccsample_data[k];
            cart_packed[i + 4 + k] = 1;
            scopy(dfs_dir[DOS_DEV_CART][n].path, "\\CC\\");
            sappend(dfs_dir[DOS_DEV_CART][n].path, ccsample_name[k]);
            dfs_dir[DOS_DEV_CART][n].start = i + 4 + k;
            dfs_dir[DOS_DEV_CART][n].size = ccsample_size[k];
            n++;
        }
        scopy(dfs_dir[DOS_DEV_CART][n].path, "\\INC");
        dfs_dir[DOS_DEV_CART][n].start = 0;
        dfs_dir[DOS_DEV_CART][n].size = -1;
        n++;
        ccinc_init();
        for (k = 0; k < CCFILE_INCS && k < 24; k++) {       /* the headers: C:\\INC\\DOSMOD.H, STDIO.H ... */
            cart_data[i + 4 + 8 + k] = ccinc_data[k];
            cart_packed[i + 4 + 8 + k] = 1;
            scopy(dfs_dir[DOS_DEV_CART][n].path, "\\INC\\");
            sappend(dfs_dir[DOS_DEV_CART][n].path, ccinc_name[k]);
            dfs_dir[DOS_DEV_CART][n].start = i + 4 + 8 + k;
            dfs_dir[DOS_DEV_CART][n].size = ccinc_size[k];
            n++;
        }
    }
    dfs_state[DOS_DEV_CART] = DOS_ST_READY;
}

static int dos_ramdisk_create(int device, int words);

/* B:, V32BIOS's ROM volume: bios_rom was read from the last word of RAM at boot. It is
 * used only if it points into the BIOS (0x10000000-0x100FFFFF) at the volume's
 * header, "V32R", version 2, a plausible length -- another BIOS, or a cartridge that
 * has been started in another way, leaves other things there. */
static void dfs_mount_bios(void)
{
    int *rom;

    dfs_state[DOS_DEV_BIOS] = DOS_ST_ABSENT;
    bios_rom_words = 0;
    bios_tone_start = 0;
    bios_tone_end = 0;
    if (bios_rom < 0x10000000 || bios_rom > 0x100FFFF0 || (bios_rom & 0xFFF00000) != 0x10000000) {
        bios_rom = 0;
        return;
    }
    rom = (int *)bios_rom;
    if (rom[0] != DOS_BIOSVOL_MAGIC || rom[1] != 2 || rom[2] < DFS_DATA_START ||
        rom[2] > 0x100000) {
        bios_rom = 0;
        return;
    }
    bios_rom_words = rom[2];
    bios_tone_start = rom[4];
    bios_tone_end = rom[5];
    hdd_bios_base = rom[6];
    dfs_mount_vol(DOS_DEV_BIOS);
}

/* 1 when this kernel is running from the BIOS ROM (its code is up there) */
static int dos_in_bios(void)
{
    return ((int)&dos_in_bios & 0xFFF00000) == 0x10000000;
}

/* Bring up every device and choose the boot device: the memory card
 * when it is ready, else the cartridge (the install disk). */
static void dfs_init(void)
{
    int i;

    for (i = 0; i < DOS_DEVICES; i++) {
        dfs_state[i] = DOS_ST_ABSENT;
        dos_cwd[i][0] = '\0';
        if (i < DOS_DEV_RAM1)
            dfs_dir[i] = &dfs_dir_fixed[i][0];
        else if (i >= DOS_DEV_MEM5 && i <= DOS_DEV_MEM8)
            dfs_dir[i] = &dfs_dir_card[i - DOS_DEV_MEM5][0];
        else
            dfs_dir[i] = &dfs_dir_none[0];
        ram_words[i] = 0;
        ram_data[i] = NULL;
    }
    dos_ramdisk_create(DOS_DEV_RAM, DOS_RAMDISK_WORDS);   /* RAM: starts empty */
    dfs_mount_cart();
    dfs_mount_bios();
    dfs_mount(DOS_DEV_MEM);
    /* a locked (byte-addressed) card is the boot device too: CONFIG.SYS
     * on it is read first, and may be what unlocks it */
    dos_boot_dev = (dfs_state[DOS_DEV_MEM] == DOS_ST_READY ||
                    dfs_locked[DOS_DEV_MEM]) ? DOS_DEV_MEM : DOS_DEV_CART;
    /* V32DOS running from inside V32BIOS, no card to boot: the ROM disk is
     * the install disk (its AUTOEXEC.BAT offers SETUP) */
    if (dos_boot_dev == DOS_DEV_CART && dos_in_bios() &&
        dfs_state[DOS_DEV_BIOS] == DOS_ST_READY)
        dos_boot_dev = DOS_DEV_BIOS;
    /* V32BIOS booted the host disk: the ROM volume supplies V32DEV.SYS, then BOOT=D: moves on */
    if (boot_hint_disk && dos_in_bios() && dfs_state[DOS_DEV_BIOS] == DOS_ST_READY)
        dos_boot_dev = DOS_DEV_BIOS;
    dos_drive = dos_boot_dev;
}

/* BYTEADDR.SYS was switched on (or its devices changed): unlock the card,
 * and, at boot (RAM: is empty), make RAM: byte-addressed too. RAM: with
 * files on it is left alone; FORMAT RAM: converts it. */
static void dfs_driver_changed(int at_boot)
{
    int keep = dos_boot_dev;
    int i, d;

    if (dfs_state[DOS_DEV_MEM] != DOS_ST_NOCARD)
        dfs_mount(DOS_DEV_MEM);
    for (i = 0; i < DOS_DISKS; i++)         /* a host disk made before the driver was on may be a byte-addressed one */
        if (dsk[DOS_DISK_DEV(i)] != 0)
            dfs_mount_disk(DOS_DISK_DEV(i));
    if (at_boot) {
        for (i = 0; i < DOS_RAMDISKS; i++) {
            d = dfs_ram_device(i);
            if (ram_words[d] > 0 && dos_driver_serving(d) != 0) {
                dfs_format(d);
                dos_cwd[d][0] = '\0';
            }
        }
    }
    dos_boot_dev = keep;
}

/* Can data be written to the device? 0 if not, dos_errno says why. */
static int dfs_writable(int device)
{
    if (dfs_state[device] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return 0;
    }
    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS ||
        (dfs_is_disk(device) && dsk[device] != 0 && dsk[device]->readonly)) {
        dos_errno = DOS_ERR_RDONLY;
        return 0;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        dos_errno = DOS_ERR_NOCARD;
        return 0;
    }
    if (dfs_state[device] == DOS_ST_BLANK) {
        dfs_format(device);       /* a blank card is prepared on first write */
        if (dfs_state[device] != DOS_ST_READY)
            return 0;
        return 1;
    }
    if (dfs_state[device] == DOS_ST_READY)
        return 1;
    dos_errno = DOS_ERR_FOREIGN;
    return 0;
}

/* free room, in units (bytes on a byte-addressed volume) */
static int dfs_free_words(int device)
{
    int i, used = 0;

    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS)
        return 0;                 /* read-only / not mounted */
    if (dfs_state[device] != DOS_ST_READY)
        return dfs_total(device) - dfs_dstart(device);
    for (i = 0; i < DFS_ENTRIES; i++)
        if (dfs_dir[device][i].path[0] != '\0' &&
            dfs_dir[device][i].size > 0)
            used += dfs_dir[device][i].size;
    used = dfs_total(device) - dfs_dstart(device) - used;
    if (dfs_layer[device] != 0) {                  /* ...and what the card has room for */
        i = dfs_layer[device]->layer_free(device);
        if (dfs_drv[device] != 0)
            i *= dfs_drv[device]->per_word;
        if (i < used)
            used = i;
    }
    return used;
}

/* ---- directory lookups ----------------------------------------------------- */

static int dfs_find(int device, char *path)
{
    int i;

    for (i = 0; i < DFS_ENTRIES; i++)
        if (dfs_dir[device][i].path[0] != '\0' &&
            streq(dfs_dir[device][i].path, path))
            return i;
    return -1;
}

static int dfs_free_slot(int device)
{
    int i;

    for (i = 0; i < DFS_ENTRIES; i++)
        if (dfs_dir[device][i].path[0] == '\0')
            return i;
    return -1;
}

/* Where `size` words fit on the device, not counting entry `skip`'s own
 * room (its old data is about to be replaced). -1: nowhere. */
static int dfs_find_room(int device, int size, int skip)
{
    struct dfs_entry *e;
    int start = dfs_dstart(device);
    int end, i, moved;

    if (size <= 0)
        return start;
    do {
        moved = 0;
        for (i = 0; i < DFS_ENTRIES; i++) {
            if (i == skip || dfs_dir[device][i].path[0] == '\0')
                continue;
            e = &dfs_dir[device][i];
            if (e->size <= 0)
                continue;               /* directories and empty files hold no room */
            end = e->start + e->size;
            if (e->start >= start && e->start < start + size) {
                start = end;
                moved = 1;
            }
        }
    } while (moved);
    if (start + size > dfs_total(device))
        return -1;
    return start;
}

/* is `entry` inside directory `dirpath` (at any depth)? */
static int path_child_of(char *entry, char *dirpath)
{
    int n = slen(dirpath);
    int i;

    for (i = 0; i < n; i++)
        if (entry[i] != dirpath[i])
            return 0;
    return entry[n] == '\\';
}

/* The name of entry's direct child of `dirpath`, if it is one. */
static int path_list_child(char *entry, char *dirpath, char *name)
{
    int n = slen(dirpath);
    int i, j = 0;

    for (i = 0; i < n; i++)
        if (entry[i] != dirpath[i])
            return 0;
    if (entry[n] != '\\')
        return 0;
    i = n + 1;
    while (entry[i] != '\0' && entry[i] != '\\') {
        if (j >= DOS_MAX_PATH - 1)
            return 0;
        name[j] = entry[i];
        j++;
        i++;
    }
    if (entry[i] == '\\')
        return 0;               /* deeper: a grandchild, not a child */
    name[j] = '\0';
    return 1;
}

/* the last path component, without the backslash */
static void path_last(char *path, char *name)
{
    int n = slen(path);
    int k = n;

    while (k > 0 && path[k - 1] != '\\')
        k--;
    scopy(name, path + k);
}

/* Create directory entries for every parent of `path` (not path itself).
 * The caller writes the directory back when it is done. */
static int dfs_make_parents(int device, char *path)
{
    int i, n, slot;
    char partial[DOS_MAX_PATH];

    n = slen(path);
    for (i = 1; i < n; i++) {
        if (path[i] != '\\')
            continue;
        scopy(partial, path);
        partial[i] = '\0';
        if (dfs_find(device, partial) < 0) {
            slot = dfs_free_slot(device);
            if (slot < 0) {
                dos_errno = DOS_ERR_DIRFULL;
                return 0;
            }
            scopy(dfs_dir[device][slot].path, partial);
            dfs_dir[device][slot].start = 0;
            dfs_dir[device][slot].size = -1;
        }
    }
    return 1;
}

/* ---- path parsing ----------------------------------------------------------
 * "[device:][\]dir\name", the device as MEM:, M:, MEMCARD:, R:, RAM:,
 * C:, CART:, B:, BIOS: (any case). Separators \ or /, ".." and "."
 * resolved, upper case. out gets the canonical path: "" for the root,
 * else "\A\B". *device_out starts as the current device; a device
 * prefix changes it. A bare "MEM:" or "C:" yields that device's
 * current directory.
 * -------------------------------------------------------------------------- */

static int dos_parse_path(char *out, int *device_out, char *given)
{
    int device = dos_drive;
    int i = 0, j = 0, n, c, absolute;
    char comp[DOS_MAX_PATH];
    char dev[12];

    out[0] = '\0';
    /* a device prefix: letters, then ':', before anything else */
    j = 0;
    while (((given[i] >= 'A' && given[i] <= 'Z') ||
            (given[i] >= 'a' && given[i] <= 'z') ||
            (j > 0 && given[i] >= '0' && given[i] <= '9')) && j < 11) {
        dev[j] = upch(given[i]);
        j++;
        i++;
    }
    if (given[i] == ':' && j > 0) {
        dev[j] = '\0';
        device = dos_dev_by_name(dev);
        if (device < 0) {
            dos_errno = DOS_ERR_NODEV;
            return 0;
        }
        i++;
    } else {
        device = dos_drive;
        i = 0;
    }
    absolute = 0;
    if (given[i] == '\\' || given[i] == '/') {
        absolute = 1;
        while (given[i] == '\\' || given[i] == '/')
            i++;
    }
    if (!absolute)
        scopy(out, dos_cwd[device]);
    for (;;) {
        j = 0;
        while (given[i] != '\0' && given[i] != '\\' && given[i] != '/') {
            c = upch(given[i]);
            if (c < 33 || c > 126) {
                dos_errno = DOS_ERR_PATH;
                return 0;
            }
            if (j >= DOS_MAX_PATH - 1) {
                dos_errno = DOS_ERR_PATH;
                return 0;
            }
            comp[j] = c;
            j++;
            i++;
        }
        comp[j] = '\0';
        if (comp[0] != '\0' && !streq(comp, ".")) {
            if (streq(comp, "..")) {
                n = slen(out);
                while (n > 0 && out[n - 1] != '\\')
                    n--;
                if (n > 0)
                    n--;
                out[n] = '\0';
            } else {
                n = slen(out);
                if (n + j + 1 >= DOS_MAX_PATH) {
                    dos_errno = DOS_ERR_PATH;
                    return 0;
                }
                out[n] = '\\';
                scopy(out + n + 1, comp);
            }
        }
        if (given[i] == '\0')
            break;
        i++;
    }
    *device_out = device;
    return 1;
}

/* "MEM:\BIN" (root shown as "MEM:\"), the current device and directory. */
static void dos_show_cwd(char *out)
{
    scopy(out, dfs_devname(dos_drive));
    if (dos_cwd[dos_drive][0] == '\0')
        sappend(out, "\\");
    else
        sappend(out, dos_cwd[dos_drive]);
}

static char *dos_errmsg(void)
{
    if (dos_errno == DOS_ERR_NOCARD)
        return "No memory card in MEM:";
    if (dos_errno == DOS_ERR_FOREIGN && dfs_locked[DOS_DEV_MEM])
        return "MEM: is byte-addressed: BYTEADDR.SYS is not loaded";
    if (dos_errno == DOS_ERR_FOREIGN)
        return "The card in MEM: belongs to another program";
    if (dos_errno == DOS_ERR_BADMODE)
        return "BYTEADDR.SYS is not loaded for that device";
    if (dos_errno == DOS_ERR_BADSIZE)
        return "RAM disk size must be 16K to 1M words";
    if (dos_errno == DOS_ERR_NOTFOUND)
        return "File not found";
    if (dos_errno == DOS_ERR_EXISTS)
        return "File already exists";
    if (dos_errno == DOS_ERR_DIRFULL)
        return "Directory full";
    if (dos_errno == DOS_ERR_DISKFULL)
        return "Disk full";
    if (dos_errno == DOS_ERR_PATH)
        return "Invalid path";
    if (dos_errno == DOS_ERR_ISDIR)
        return "That is a directory";
    if (dos_errno == DOS_ERR_NOTDIR)
        return "Not a directory";
    if (dos_errno == DOS_ERR_OPEN)
        return "Too many files open, or out of memory";
    if (dos_errno == DOS_ERR_INUSE)
        return "File is open";
    if (dos_errno == DOS_ERR_NOTEMPTY)
        return "Directory not empty";
    if (dos_errno == DOS_ERR_NODEV)
        return "No such device";
    if (dos_errno == DOS_ERR_RDONLY)
        return "Read-only device";
    if (dos_errno == DOS_ERR_ABSENT)
        return "Device not available";
    if (dos_errno == DOS_ERR_IO)
        return "The disk did not answer (is the host running?)";
    return "Error";
}

/* ---- open files ------------------------------------------------------------ */

static struct dos_file dos_files[DOS_MAX_OPEN];

/* Returns a handle (0..DOS_MAX_OPEN-1) or -1 with dos_errno set.
 * writing 0: read the file that must exist; writing 1: create/truncate. */
static int dos_fopen(char *name, int writing)
{
    char path[DOS_MAX_PATH];
    struct dos_file *f;
    int device, i, h, idx;

    if (!dos_parse_path(path, &device, name))
        return -1;
    if (dfs_state[device] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        dos_errno = DOS_ERR_NOCARD;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_FOREIGN) {
        dos_errno = DOS_ERR_FOREIGN;
        return -1;
    }
    idx = dfs_find(device, path);
    if (!writing) {
        if (idx < 0 || dfs_dir[device][idx].size < 0) {
            dos_errno = DOS_ERR_NOTFOUND;
            return -1;
        }
    } else {
        if (idx >= 0 && dfs_dir[device][idx].size < 0) {
            dos_errno = DOS_ERR_ISDIR;
            return -1;
        }
        if (!dfs_writable(device))
            return -1;
    }
    h = -1;
    for (i = 0; i < DOS_MAX_OPEN; i++)
        if (!dos_files[i].used) {
            h = i;
            break;
        }
    if (h < 0) {
        dos_errno = DOS_ERR_OPEN;
        return -1;
    }
    f = &dos_files[h];
    f->used = 1;
    f->drive = device;
    scopy(f->path, path);
    f->writing = writing;
    f->pos = 0;
    f->dirty = 0;
    f->borrowed = 0;
    f->data = NULL;
    f->capacity = 0;
    if (writing) {
        f->size = 0;
        f->dirty = 1;             /* it exists, empty, once closed */
    } else {
        f->size = dfs_dir[device][idx].size;
        if (device == DOS_DEV_CART && cart_rom == 0) {
            if (cart_packed[dfs_dir[device][idx].start]) {
                /* a packed binary file: unpacked into RAM, freed at close */
                f->data = cart_decode(cart_data[dfs_dir[device][idx].start],
                                      f->size);
                if (f->data == NULL) {
                    f->used = 0;
                    dos_errno = DOS_ERR_OPEN;
                    return -1;
                }
            } else {
                /* read straight from the ROM, never malloc'd */
                f->data = (int *)cart_data[dfs_dir[device][idx].start];
                f->borrowed = 1;
            }
        } else if (f->size > 0) {
            f->data = (int *)malloc(f->size);
            if (f->data == NULL) {
                f->used = 0;
                dos_errno = DOS_ERR_OPEN;
                return -1;
            }
            dfs_read(device, (char *)f->data, dfs_dir[device][idx].start,
                     f->size);
        }
    }
    return h;
}

/* one word, or -1 at the end of the file */
static int dos_fgetc(int h)
{
    struct dos_file *f = &dos_files[h];

    if (!f->used || f->writing)
        return -1;
    if (f->pos >= f->size)
        return -1;
    return f->data[f->pos++];
}

/* stores the whole word */
static int dos_fputc(int h, int c)
{
    struct dos_file *f = &dos_files[h];
    int *p, cap;

    if (!f->used || !f->writing) {
        dos_errno = DOS_ERR_OPEN;
        return -1;
    }
    if (f->pos >= f->capacity) {
        cap = 256;
        if (f->capacity >= 256)
            cap = f->capacity * 2;
        p = (int *)realloc(f->data, cap);
        if (p == NULL) {
            dos_errno = DOS_ERR_OPEN;
            return -1;
        }
        f->data = p;
        f->capacity = cap;
    }
    f->data[f->pos] = c;
    f->pos++;
    if (f->pos > f->size)
        f->size = f->pos;
    f->dirty = 1;
    return c;
}

/* closes, and for a file open for writing writes it back to its device
 * (finding room for it, creating its parent directories). */
static int dos_fclose(int h)
{
    struct dos_file *f;
    int idx, start;

    if (h < 0 || h >= DOS_MAX_OPEN || !dos_files[h].used)
        return 0;
    f = &dos_files[h];
    if (f->writing && f->dirty) {
        if (!dfs_writable(f->drive)) {
            if (f->data != NULL && !f->borrowed)
                free(f->data);
            f->data = NULL;
            f->used = 0;
            return -1;
        }
        idx = dfs_find(f->drive, f->path);
        if (idx < 0) {
            idx = dfs_free_slot(f->drive);
            if (idx < 0) {
                if (f->data != NULL && !f->borrowed)
                    free(f->data);
                f->data = NULL;
                f->used = 0;
                dos_errno = DOS_ERR_DIRFULL;
                return -1;
            }
            scopy(dfs_dir[f->drive][idx].path, f->path);
        }
        start = dfs_find_room(f->drive, f->size, idx);
        if (start >= 0 && dfs_layer[f->drive] != 0 &&
            f->size > dfs_layer[f->drive]->layer_free(f->drive) *
                      (dfs_drv[f->drive] != 0 ? dfs_drv[f->drive]->per_word : 1))
            start = -1;                           /* the compressed volume is full */
        if (start < 0) {
            if (f->data != NULL && !f->borrowed)
                free(f->data);
            f->data = NULL;
            f->used = 0;
            dos_errno = DOS_ERR_DISKFULL;
            return -1;
        }
        dfs_io_error = 0;
        dos_errno = 0;
        if (f->size > 0)
            dfs_write(f->drive, (char *)f->data, start, f->size);
        dfs_sync(f->drive);
        if (dfs_io_error) {                       /* the card ran out while writing, or the disk did not answer */
            dfs_io_error = 0;
            if (f->data != NULL && !f->borrowed)
                free(f->data);
            f->data = NULL;
            f->used = 0;
            if (dos_errno != DOS_ERR_IO)
                dos_errno = DOS_ERR_DISKFULL;
            return -1;
        }
        dfs_dir[f->drive][idx].start = start;
        dfs_dir[f->drive][idx].size = f->size;
        dfs_make_parents(f->drive, f->path);
        dfs_write_dir(f->drive);
        dfs_sync(f->drive);
    }
    if (f->data != NULL && !f->borrowed)
        free(f->data);
    f->data = NULL;
    f->used = 0;
    return 0;
}

/* ---- single operations ------------------------------------------------------ */

static int dos_delete(char *name)
{
    char path[DOS_MAX_PATH];
    int device, idx, i;

    if (!dos_parse_path(path, &device, name))
        return -1;
    if (dfs_state[device] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        dos_errno = DOS_ERR_NOCARD;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_FOREIGN) {
        dos_errno = DOS_ERR_FOREIGN;
        return -1;
    }
    idx = dfs_find(device, path);
    if (idx < 0) {
        dos_errno = DOS_ERR_NOTFOUND;
        return -1;
    }
    if (dfs_dir[device][idx].size < 0) {
        dos_errno = DOS_ERR_ISDIR;
        return -1;
    }
    for (i = 0; i < DOS_MAX_OPEN; i++)
        if (dos_files[i].used && dos_files[i].drive == device &&
            streq(dos_files[i].path, path)) {
            dos_errno = DOS_ERR_INUSE;
            return -1;
        }
    if (!dfs_writable(device))
        return -1;
    dfs_dir[device][idx].path[0] = '\0';
    dfs_write_dir(device);
    return 0;
}

/* DOS REN: a bare new name renames within the old file's directory;
 * a path moves the file (directories too, on the same device only). */
static int dos_rename(char *oldname, char *newname)
{
    char p1[DOS_MAX_PATH];
    char p2[DOS_MAX_PATH];
    int d1, d2, i, k, n, idx;

    if (!dos_parse_path(p1, &d1, oldname))
        return -1;
    i = 0;
    while (newname[i] != '\0' && newname[i] != '\\' && newname[i] != '/' &&
           newname[i] != ':')
        i++;
    if (newname[i] == '\0') {
        /* bare name: parent of p1 + the new name */
        n = slen(p1);
        k = n;
        while (k > 0 && p1[k - 1] != '\\')
            k--;
        for (i = 0; i < k; i++)
            p2[i] = p1[i];
        n = 0;
        while (newname[n] != '\0' && k + n < DOS_MAX_PATH - 1) {
            p2[k + n] = upch(newname[n]);
            n++;
        }
        p2[k + n] = '\0';
    } else {
        if (!dos_parse_path(p2, &d2, newname))
            return -1;
        if (d2 != d1) {
            /* a rename never moves data between devices */
            dos_errno = DOS_ERR_PATH;
            return -1;
        }
    }
    if (dfs_state[d1] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return -1;
    }
    if (dfs_state[d1] == DOS_ST_NOCARD) {
        dos_errno = DOS_ERR_NOCARD;
        return -1;
    }
    if (dfs_state[d1] == DOS_ST_FOREIGN) {
        dos_errno = DOS_ERR_FOREIGN;
        return -1;
    }
    idx = dfs_find(d1, p1);
    if (idx < 0) {
        dos_errno = DOS_ERR_NOTFOUND;
        return -1;
    }
    if (dfs_find(d1, p2) >= 0) {
        dos_errno = DOS_ERR_EXISTS;
        return -1;
    }
    /* a directory cannot move into itself */
    if (dfs_dir[d1][idx].size < 0) {
        n = slen(p1);
        if (slen(p2) > n) {
            k = 1;
            for (i = 0; i < n; i++)
                if (p1[i] != p2[i])
                    k = 0;
            if (k && p2[n] == '\\') {
                dos_errno = DOS_ERR_PATH;
                return -1;
            }
        }
    }
    if (!dfs_writable(d1))
        return -1;
    if (!dfs_make_parents(d1, p2))
        return -1;
    scopy(dfs_dir[d1][idx].path, p2);
    dfs_write_dir(d1);
    return 0;
}

static int dos_mkdir(char *name)
{
    char path[DOS_MAX_PATH];
    int device, slot;

    if (!dos_parse_path(path, &device, name))
        return -1;
    if (path[0] == '\0') {
        dos_errno = DOS_ERR_EXISTS;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        dos_errno = DOS_ERR_NOCARD;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_FOREIGN) {
        dos_errno = DOS_ERR_FOREIGN;
        return -1;
    }
    if (dfs_find(device, path) >= 0) {
        dos_errno = DOS_ERR_EXISTS;
        return -1;
    }
    if (!dfs_writable(device))
        return -1;
    slot = dfs_free_slot(device);
    if (slot < 0) {
        dos_errno = DOS_ERR_DIRFULL;
        return -1;
    }
    scopy(dfs_dir[device][slot].path, path);
    dfs_dir[device][slot].start = 0;
    dfs_dir[device][slot].size = -1;
    dfs_make_parents(device, path);
    dfs_write_dir(device);
    return 0;
}

static int dos_rmdir(char *name)
{
    char path[DOS_MAX_PATH];
    int device, idx, i;

    if (!dos_parse_path(path, &device, name))
        return -1;
    if (dfs_state[device] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        dos_errno = DOS_ERR_NOCARD;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_FOREIGN) {
        dos_errno = DOS_ERR_FOREIGN;
        return -1;
    }
    idx = dfs_find(device, path);
    if (idx < 0 || dfs_dir[device][idx].size >= 0) {
        dos_errno = DOS_ERR_NOTDIR;
        return -1;
    }
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[device][i].path[0] == '\0')
            continue;
        if (path_child_of(dfs_dir[device][i].path, path)) {
            dos_errno = DOS_ERR_NOTEMPTY;
            return -1;
        }
    }
    if (!dfs_writable(device))
        return -1;
    dfs_dir[device][idx].path[0] = '\0';
    dfs_write_dir(device);
    return 0;
}

static int dos_setcwd(char *name)
{
    char path[DOS_MAX_PATH];
    int device, idx;

    if (!dos_parse_path(path, &device, name))
        return -1;
    if (dfs_state[device] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return -1;
    }
    if (path[0] == '\0') {
        dos_drive = device;
        dos_cwd[device][0] = '\0';
        return 0;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        dos_errno = DOS_ERR_NOCARD;
        return -1;
    }
    if (dfs_state[device] == DOS_ST_FOREIGN) {
        dos_errno = DOS_ERR_FOREIGN;
        return -1;
    }
    idx = dfs_find(device, path);
    if (idx < 0 || dfs_dir[device][idx].size >= 0) {
        dos_errno = DOS_ERR_NOTFOUND;
        return -1;
    }
    dos_drive = device;
    scopy(dos_cwd[device], path);
    return 0;
}

/* ---- RAM disks that come and go ---------------------------------------------- */

/* Is anything open on the device? */
static int dos_files_on(int device)
{
    int i;

    for (i = 0; i < DOS_MAX_OPEN; i++)
        if (dos_files[i].used && dos_files[i].drive == device)
            return 1;
    return 0;
}

/* Make a RAM disk of `words` words, formatted and empty: device is DOS_DEV_RAM or
 * DOS_DEV_RAM1..7, or -1 for the first one that does not exist. An existing one is made
 * again (its files are lost). The device number, or -1 with dos_errno set. */
static int dos_ramdisk_create(int device, int words)
{
    struct dfs_entry *dir = NULL;
    int *mem;
    int i, old;

    if (words < DOS_RAMDISK_MIN || words > DOS_RAMDISK_MAX) {
        dos_errno = DOS_ERR_BADSIZE;
        return -1;
    }
    if (device < 0) {
        for (i = 0; i < DOS_RAMDISKS; i++)
            if (ram_words[dfs_ram_device(i)] == 0) {
                device = dfs_ram_device(i);
                break;
            }
        if (device < 0) {
            dos_errno = DOS_ERR_DIRFULL;       /* all eight are made */
            return -1;
        }
    } else if (!dfs_is_ram(device)) {
        dos_errno = DOS_ERR_NODEV;
        return -1;
    }
    if (dos_files_on(device)) {
        dos_errno = DOS_ERR_INUSE;
        return -1;
    }
    mem = (int *)malloc(words);
    if (mem == NULL) {
        dos_errno = DOS_ERR_DISKFULL;
        return -1;
    }
    if (device >= DOS_DEV_RAM1 && dfs_dir[device] == &dfs_dir_none[0]) {
        dir = (struct dfs_entry *)malloc(DFS_ENTRIES * DFS_ENTRY_WORDS);
        if (dir == NULL) {
            free(mem);
            dos_errno = DOS_ERR_DISKFULL;
            return -1;
        }
        dfs_dir[device] = dir;
    }
    old = ram_words[device];
    if (old > 0)
        free(ram_data[device]);
    ram_data[device] = mem;
    ram_words[device] = words;
    for (i = 0; i < 24; i++)
        mem[i] = 0;                     /* the signature and header: not a stale volume */
    dfs_clear(device);
    dfs_state[device] = DOS_ST_BLANK;
    dos_cwd[device][0] = '\0';
    dfs_format(device);
    return device;
}

/* Remove a RAM disk and give its memory back. 1, or 0 with dos_errno set. */
static int dos_ramdisk_remove(int device)
{
    if (!dfs_is_ram(device) || ram_words[device] == 0) {
        dos_errno = DOS_ERR_NODEV;
        return 0;
    }
    if (dos_files_on(device) || device == dos_drive) {
        dos_errno = DOS_ERR_INUSE;
        return 0;
    }
    free(ram_data[device]);
    ram_data[device] = NULL;
    ram_words[device] = 0;
    dfs_clear(device);
    dfs_state[device] = DOS_ST_ABSENT;
    if (device >= DOS_DEV_RAM1) {
        free(dfs_dir[device]);
        dfs_dir[device] = &dfs_dir_none[0];
    }
    dos_cwd[device][0] = '\0';
    return 1;
}

/* ---- host disks: the disks a driver registers (V32DEV.SYS) ------------------------ */

/* A host disk is one V32DFS volume, or laid out like a memory card (layout v4, docs/BOOT.md: header, boot sector
 * with a partition table, volumes), and then each mountable type-1 entry is a volume of its own, DISK:, DISK2: ...
 * in the next free slots. `dsk[device]` is the disk, dfs_base/dfs_span say where on it the volume is. */

static int dsk_busy(int device)
{
    return dos_files_on(device) || device == dos_drive;
}

/* how host disk d is laid out: 0 plain, 1 partitioned (the first BOOT_HEADER words of the boot sector in bs[],
 * its size in *bootsz), -1 a damaged table, -2 the disk did not answer (dos_errno says so) */
static int dsk_read_layout(struct dos_disk *d, int *bs, int *bootsz)
{
    char sig[20];
    int hdr[4];

    if (!d->read(d->id, (int *)sig, 0, 20) || !d->read(d->id, hdr, 20, 4)) {
        dos_errno = DOS_ERR_IO;
        return -2;
    }
    if (dfs_sig_kind(sig) != DOS_ST_READY)
        return 0;
    if (hdr[0] != DFS_MAGIC || hdr[1] != DFS_VERSION_PART)
        return 0;
    if (hdr[2] != BOOT_START || hdr[3] < BOOT_HEADER || hdr[3] > BOOT_AREA || BOOT_START + hdr[3] > d->words)
        return -1;
    if (!d->read(d->id, bs, hdr[2], BOOT_HEADER)) {
        dos_errno = DOS_ERR_IO;
        return -2;
    }
    if (bs[0] != BOOT_MAGIC)
        return -1;
    *bootsz = hdr[3];
    return 1;
}

/* Put volume (base, span) of host disk d in the next free DISK: slot and mount it: its device, or -1
 * with dos_errno set (all eight taken, no memory, the disk did not answer) */
static int dsk_attach(struct dos_disk *d, int base, int span)
{
    struct dfs_entry *dir;
    int i, device = -1;

    for (i = 0; i < DOS_DISKS; i++)
        if (dsk[DOS_DISK_DEV(i)] == 0) {
            device = DOS_DISK_DEV(i);
            break;
        }
    if (device < 0) {
        dos_errno = DOS_ERR_DIRFULL;           /* all eight are taken */
        return -1;
    }
    dir = (struct dfs_entry *)malloc(DFS_ENTRIES * DFS_ENTRY_WORDS);
    if (dir == NULL) {
        dos_errno = DOS_ERR_DISKFULL;
        return -1;
    }
    dfs_dir[device] = dir;
    dsk[device] = d;
    dfs_base[device] = base;
    dfs_span[device] = span;
    dos_cwd[device][0] = '\0';
    if (!dfs_mount_disk(device)) {
        dsk[device] = 0;
        dfs_base[device] = 0;
        dfs_span[device] = 0;
        dfs_dir[device] = &dfs_dir_none[0];
        free(dir);
        return -1;
    }
    return device;
}

/* take a volume away (nothing is checked) */
static void dsk_detach(int device)
{
    dfs_clear(device);
    dfs_state[device] = DOS_ST_ABSENT;
    free(dfs_dir[device]);
    dfs_dir[device] = &dfs_dir_none[0];
    dsk[device] = 0;
    dfs_base[device] = 0;
    dfs_span[device] = 0;
    dos_cwd[device][0] = '\0';
}

/* the volumes of the host disk `device` is one of, in the order of the disk (by first word) */
static int dsk_volumes(int device, int *devs)
{
    struct dos_disk *d;
    int i, j, n = 0, t;

    if (!dfs_is_disk(device) || dsk[device] == 0)
        return 0;
    d = dsk[device];
    for (i = 0; i < DOS_DISKS; i++)
        if (dsk[DOS_DISK_DEV(i)] == d)
            devs[n++] = DOS_DISK_DEV(i);
    for (i = 1; i < n; i++)                  /* a handful: insertion sort by first word */
        for (j = i; j > 0 && dfs_base[devs[j]] < dfs_base[devs[j - 1]]; j--) {
            t = devs[j];
            devs[j] = devs[j - 1];
            devs[j - 1] = t;
        }
    return n;
}

/* Make the volumes of host disk d: one for every mountable entry of its table, or one for the whole disk.
 * The first volume's device, or -1 with dos_errno set. Volumes that do not get a slot are left out. */
static int dsk_mount_all(struct dos_disk *d)
{
    int bs[BOOT_HEADER];
    int att[DOS_VOLUMES];
    int bootsz = 0, kind, p, dev, i, na = 0;
    int *e;

    kind = dsk_read_layout(d, bs, &bootsz);
    if (kind == -2)
        return -1;
    if (kind == 1) {
        for (p = 0; p < BOOT_PARTS && na < DOS_VOLUMES; p++) {
            e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS;
            if (!part_mountable(bs, bootsz, p, d->words))
                continue;
            dev = dsk_attach(d, e[1], e[2]);
            if (dev < 0) {
                if (na == 0 || dos_errno == DOS_ERR_IO) {    /* the disk is not usable: undo */
                    for (i = 0; i < na; i++)
                        dsk_detach(att[i]);
                    return -1;
                }
                break;                      /* no more slots: the rest are not mounted */
            }
            att[na++] = dev;
        }
    }
    if (na == 0)                            /* plain, or a table with nothing of ours in it: the whole disk */
        return dsk_attach(d, 0, d->words);
    return att[0];
}

/* Make DISK: (or the next free slots DISK2: .. DISK8:) out of `d` and mount its volume(s). The first
 * volume's device number, or -1 with dos_errno set. The disk stays the driver's: it must stay valid until
 * dos_disk_remove. The directories are allocated here, as a RAM disk's is. */
static int dos_disk_register(struct dos_disk *d)
{
    if (d->words < DOS_RAMDISK_MIN) {
        dos_errno = DOS_ERR_BADSIZE;
        return -1;
    }
    return dsk_mount_all(d);
}

/* Take a disk away (all its volumes). 1, or 0 with dos_errno set (a file is open on one of them, or it is
 * the current drive). */
static int dos_disk_remove(int device)
{
    int devs[DOS_DISKS];
    int n, i;

    n = dsk_volumes(device, devs);
    if (n == 0) {
        dos_errno = DOS_ERR_NODEV;
        return 0;
    }
    for (i = 0; i < n; i++)
        if (dsk_busy(devs[i])) {
            dos_errno = DOS_ERR_INUSE;
            return 0;
        }
    for (i = 0; i < n; i++)
        dsk_detach(devs[i]);
    return 1;
}

/* the first volume `d` was registered as, or -1 */
static int dos_disk_device(struct dos_disk *d)
{
    int devs[DOS_DISKS];
    int i;

    for (i = 0; i < DOS_DISKS; i++)
        if (dsk[DOS_DISK_DEV(i)] == d)
            return dsk_volumes(DOS_DISK_DEV(i), devs) > 0 ? devs[0] : -1;
    return -1;
}

/* Read the volumes of a disk again (the host may have changed the image). If the image is laid out the same
 * way the volumes are just mounted again; if not (another table) they are made again, which needs that no
 * file is open on them. The first volume it is afterwards, -1 when there is none. */
static int dos_disk_remount(int device)
{
    struct dos_disk *d;
    int devs[DOS_DISKS];
    int bs[BOOT_HEADER];
    int bootsz = 0, kind, n, i, p, same, k;
    int *e;

    n = dsk_volumes(device, devs);
    if (n == 0)
        return -1;
    d = dsk[device];
    kind = dsk_read_layout(d, bs, &bootsz);
    same = 1;
    if (kind == -2) {
        same = 1;                            /* it did not answer: what is there stays, and says so below */
    } else if (kind == 1) {
        k = 0;
        for (p = 0; p < BOOT_PARTS; p++) {
            e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS;
            if (!part_mountable(bs, bootsz, p, d->words))
                continue;
            if (k >= n || dfs_base[devs[k]] != e[1] || dfs_span[devs[k]] != e[2])
                same = 0;
            k++;
        }
        if (k != n)
            same = 0;
    } else {
        same = n == 1 && dfs_base[devs[0]] == 0 && dfs_span[devs[0]] == d->words;
    }
    if (!same) {
        for (i = 0; i < n; i++)
            if (dsk_busy(devs[i])) {
                same = 1;                    /* in use: keep the old layout for now */
                dos_errno = DOS_ERR_INUSE;
                break;
            }
    }
    if (same) {
        for (i = 0; i < n; i++)
            dfs_mount_disk(devs[i]);
        return devs[0];
    }
    for (i = 0; i < n; i++)
        dsk_detach(devs[i]);
    return dsk_mount_all(d);
}

/* How the host disk of `device` is laid out (see dosapi.h: disk_layout) */
static int dos_disk_layout(int device, int *bs, int *bootsz, int *total)
{
    if (!dfs_is_disk(device) || dsk[device] == 0)
        return 0;
    *total = dsk[device]->words;
    return dsk_read_layout(dsk[device], bs, bootsz);
}

/* Words of the whole host disk `device` is a volume of (version 16, dosapi.h: disk_read / disk_write): from the disk's
 * first word, below the volumes. 1 if done, 0 if not (dos_errno says why). */
static int dos_disk_raw(int device, int *buf, int off, int n, int writing)
{
    struct dos_disk *d;

    if (!dfs_is_disk(device) || dsk[device] == 0) {
        dos_errno = DOS_ERR_NODEV;
        return 0;
    }
    d = dsk[device];
    if (off < 0 || n < 0 || off + n > d->words) {
        dos_errno = DOS_ERR_BADMODE;
        return 0;
    }
    if (writing && d->readonly) {
        dos_errno = DOS_ERR_RDONLY;
        return 0;
    }
    if (!(writing ? d->write(d->id, buf, off, n) : d->read(d->id, buf, off, n))) {
        dos_errno = DOS_ERR_IO;
        return 0;
    }
    return 1;
}

/* a dot on the screen, now: a host disk answers slowly, and a long job shows that it is still working */
static void dfs_tick(void)
{
    printf(".");
    v32term_flush();
}

/* clear n words of the host disk d from word `at` (a new v32nix volume starts blank). 1, or 0 if a write failed */
static int dsk_clear(struct dos_disk *d, int at, int n)
{
    int z[256], i, w;

    for (i = 0; i < 256; i++)
        z[i] = 0;
    for (w = 0; w < n; w += 256)
        if (!d->write(d->id, z, at + w, 256))
            return 0;
    return 1;
}

/* Lay the host disk of `device` out again: count volumes (0: one plain volume) of size[i] words (0: an
 * equal share), each formatted, word- or byte-addressed as mode[i] says (mode[i] 2: a boot image area, 3: a blank v32nix
 * volume, neither formatted). 1, or 0 with dos_errno set. */
static int dos_disk_partition(int device, int count, int *size, int *mode)
{
    struct dos_disk *d;
    int devs[DOS_DISKS];
    char sig[20];
    int hdr[4];
    int bs[BOOT_HEADER];
    int *sec;
    int *e;
    int n, i, ended, each, fixed, autos, at, len, kind, bootsz = 0, total, first, k, vols;

    n = dsk_volumes(device, devs);
    if (n == 0) {
        dos_errno = DOS_ERR_NODEV;
        return 0;
    }
    d = dsk[device];
    if (d->readonly) {
        dos_errno = DOS_ERR_RDONLY;
        return 0;
    }
    if (count < 0 || count > DOS_VOLUMES) {
        dos_errno = DOS_ERR_BADMODE;
        return 0;
    }
    for (i = 0; i < n; i++)
        if (dsk_busy(devs[i])) {
            dos_errno = DOS_ERR_INUSE;
            return 0;
        }
    total = d->words;
    vols = 0;
    fixed = 0;
    autos = 0;
    if (count > 0 && !part_sizes_ok(count, size, mode, &fixed, &autos, &vols)) {
        dos_errno = DOS_ERR_BADMODE;
        return 0;
    }
    each = 0;
    if (autos > 0)
        each = (total - PART_FIRST - fixed) / autos;
    if (count > 0 && (fixed > total - PART_FIRST || (autos > 0 && each < PART_MIN))) {
        dos_errno = DOS_ERR_DISKFULL;
        return 0;
    }
    ended = 0;
    for (i = 0; i < 20; i++) {
        sig[i] = 0;
        if (!ended) {
            sig[i] = dfs_signature[i];
            if (dfs_signature[i] == '\0')
                ended = 1;
        }
    }
    if (count == 0) {
        /* the plain layout: forget the table (the volume is made below, over the whole disk) */
        hdr[0] = 0;
        hdr[1] = 0;
        hdr[2] = 0;
        hdr[3] = 0;
        if (!d->write(d->id, (int *)sig, 0, 20) || !d->write(d->id, hdr, 20, 4)) {
            dos_errno = DOS_ERR_IO;
            return 0;
        }
    } else {
        sec = (int *)malloc(BOOT_AREA);
        if (sec == NULL) {
            dos_errno = DOS_ERR_DISKFULL;
            return 0;
        }
        for (i = 0; i < BOOT_AREA; i++)
            sec[i] = 0;
        kind = dsk_read_layout(d, bs, &bootsz);     /* keep the boot image there is */
        if (kind > 0)
            d->read(d->id, sec, BOOT_START, bootsz);
        else
            bootsz = BOOT_HEADER;
        sec[0] = BOOT_MAGIC;
        if (kind <= 0 || sec[1] == 0)
            sec[1] = BOOT_FIXED;
        if (kind <= 0)
            for (i = 2; i < BOOT_HEADER; i++)
                sec[i] = 0;
        for (i = 0; i < BOOT_PARTS * BOOT_PART_WORDS; i++)
            sec[BOOT_PART_AT + i] = 0;
        at = PART_FIRST;
        for (i = 0; i < count; i++) {
            len = (size == NULL || size[i] == 0) ? each : size[i];
            e = sec + BOOT_PART_AT + i * BOOT_PART_WORDS;
            e[0] = (mode != NULL && mode[i] == 2) ? PART_BOOT : (mode != NULL && mode[i] == 3) ? PART_NIX : PART_DFS;
            e[1] = at;
            e[2] = len;
            at += len;
        }
        hdr[0] = DFS_MAGIC;
        hdr[1] = DFS_VERSION_PART;
        hdr[2] = BOOT_START;
        hdr[3] = bootsz;
        if (!d->write(d->id, (int *)sig, 0, 20) || !d->write(d->id, hdr, 20, 4) ||
            !d->write(d->id, sec, BOOT_START, bootsz)) {
            free(sec);
            dos_errno = DOS_ERR_IO;
            return 0;
        }
        for (i = 0; i < count; i++) {        /* a boot image area starts empty (what the BIOS finds there is stale) */
            e = sec + BOOT_PART_AT + i * BOOT_PART_WORDS;
            if (e[0] == PART_NIX && !dsk_clear(d, e[1], NIX_BLANK)) {
                free(sec);
                dos_errno = DOS_ERR_IO;
                return 0;
            }
            if (e[0] == PART_BOOT) {
                for (k = 0; k < 4; k++)
                    hdr[k] = 0;
                if (!d->write(d->id, hdr, e[1], 4) || !d->write(d->id, hdr, e[1] + 4, 4)) {
                    free(sec);
                    dos_errno = DOS_ERR_IO;
                    return 0;
                }
            }
        }
        free(sec);
    }
    dfs_tick();                              /* the layout is written */
    for (i = 0; i < n; i++)
        dsk_detach(devs[i]);
    first = dsk_mount_all(d);
    if (first < 0)
        return 0;
    n = dsk_volumes(first, devs);
    if (count > 0 && n < vols) {             /* not enough free slots for all of them */
        dos_errno = DOS_ERR_DIRFULL;
        return 0;
    }
    k = 0;
    for (i = 0; i < n; i++) {
        while (mode != NULL && k < count && (mode[k] == 2 || mode[k] == 3))
            k++;                             /* a boot image area or a v32nix volume is not a V32DFS volume */
        dfs_format_mode = (mode != NULL && k < count && mode[k] == 1) ? 1 : 0;
        k++;
        dfs_format(devs[i]);
        dfs_format_mode = -1;
        if (dfs_state[devs[i]] != DOS_ST_READY)
            return 0;
        dfs_tick();                          /* a volume is formatted */
    }
    return 1;
}
