/* ****************************************************************************
 *  dosapi.h -- what V32DOS and its loadable modules share. Included by
 *  V32DOS.c and by every module source (through dosmod.h).
 *
 *  A MODULE is a driver or a program that arrives as code, in a file: the
 *  host tool v32mod (tools/v32mod.c) turns a C source into a relocatable
 *  image, and the loader (src/loader.c) reads it into RAM, fixes its
 *  addresses and runs it. A module is built as a program of its own and
 *  cannot name a function of V32DOS, nor of the libc: it reaches the system
 *  only through `struct dos_api`, a table of pointers the loader hands it
 *  (module source: `os->puts("hello\n")`; see mod/dosmod.h).
 *
 *  This file holds that table, the structures that cross the boundary
 *  (the directory entry, the driver) and the constants they are made of.
 *  It uses no libc and no V32DOS function, so it can be compiled into both
 *  sides. The table grows at its end and `version` says how much of it
 *  there is. Version 6 changed the device table and version 7 the driver
 *  struct (a module built for an older version is refused:
 *  DOSAPI_MIN_VERSION); from there on a module built for version N runs on
 *  any later one again.
 * ****************************************************************************/

#ifndef DOSAPI_H
#define DOSAPI_H

#define DOSAPI_VERSION     20
#define MOD_MAX_WORDS      524288  /* the loader's limit on a module's image and on its data (it was 65536 up to API 18) */
#define DOSAPI_MIN_VERSION 15      /* older modules saw another device table or driver struct */

#define DOS_LINE_MAX       96      /* longest command line */

/* the screen (version 5): 80 x 24 cells; a cell is a character with an
 * attribute, as os->term_set and os->term_text take them */
#define DOS_ROWS           24
#define DOS_COLS           80
#define DOS_ATTR_REVERSE   0x0100      /* black on colour */
#define DOS_INK(n)         ((n) << 12) /* ink 0-15 (0 is the normal one) */
/* the codes os->getkey and os->keyhit return besides plain characters */
#define DOS_KEY_UP         1
#define DOS_KEY_DOWN       2
#define DOS_KEY_LEFT       3
#define DOS_KEY_RIGHT      4
#define DOS_KEY_BACKSPACE  8
#define DOS_KEY_TAB        9
#define DOS_KEY_ENTER      13
#define DOS_KEY_F1         14      /* F1 to F12 are 14 to 25 */
#define DOS_KEY_ESC        27
#define DOS_KEY_DELETE     127
/* why a file or device call failed (os->last_error; os->print_error says it in words) */
#define DOS_ERR_NONE       0       /* none */
#define DOS_ERR_NOCARD     1
#define DOS_ERR_FOREIGN    2
#define DOS_ERR_NOTFOUND   3
#define DOS_ERR_EXISTS     4
#define DOS_ERR_DIRFULL    5
#define DOS_ERR_DISKFULL   6
#define DOS_ERR_PATH       7
#define DOS_ERR_ISDIR      8
#define DOS_ERR_NOTDIR     9
#define DOS_ERR_OPEN       10
#define DOS_ERR_INUSE      11
#define DOS_ERR_NOTEMPTY   12
#define DOS_ERR_NODEV      13      /* no device with that name */
#define DOS_ERR_RDONLY     14      /* the device cannot be written */
#define DOS_ERR_ABSENT     15      /* the device is not mounted */
#define DOS_ERR_BADMODE    16      /* FORMAT /B without BYTEADDR.SYS loaded */
#define DOS_ERR_BADSIZE    17      /* a RAM disk size out of range */
#define DOS_ERR_IO         18      /* a DISK: could not be read or written (the host did not answer) */

#define DOS_MAX_PATH       63      /* longest full path, in characters */
#define DOS_DEVICES        26      /* the device table: 0-6 fixed, 7-13 RAM disks, 14-17 DISK:..DISK4: (a driver registers each), 18-21 MEM5:..MEM8:, 22-25 DISK5:..DISK8: */
#define DOS_DEV_MEM        0       /* the memory card (its first volume) */
#define DOS_DEV_RAM        1       /* the RAM disk */
#define DOS_DEV_CART       2       /* the cartridge (read-only) */
#define DOS_DEV_BIOS       3       /* the BIOS's ROM volume (read-only; absent without V32BIOS) */
#define DOS_DEV_MEM2       4       /* the memory card's second volume */
#define DOS_DEV_MEM3       5       /* ...third */
#define DOS_DEV_MEM4       6       /* ...fourth */
#define DOS_DEV_RAM1       7       /* RAM1: ... RAM7: are 7 to 13: more RAM disks, made on demand */
#define DOS_DEV_RAM7       13
#define DOS_DEV_DISK       14      /* DISK: (D:), DISK2: ... DISK4: are 14 to 17: disks a driver gives (V32DEV.SYS: the */
#define DOS_DEV_DISK4      17      /* block channels of the memory card's mailbox); absent until it registers one */
#define DOS_DEV_MEM5       18      /* the memory card's fifth volume... (version 12: the card has up to eight) */
#define DOS_DEV_MEM6       19
#define DOS_DEV_MEM7       20
#define DOS_DEV_MEM8       21
#define DOS_DEV_DISK5      22      /* DISK5: ... DISK8: (version 15: eight host volumes; a partitioned host disk takes several) */
#define DOS_DEV_DISK8      25
/* the card's volume number i (0 is MEM:, 1 is MEM2:...) as a device number, and the other way round */
#define DOS_VOL_DEV(i)     ((i) == 0 ? DOS_DEV_MEM : ((i) < 4 ? DOS_DEV_MEM2 + (i) - 1 : DOS_DEV_MEM5 + (i) - 4))
#define DOS_DEV_IS_CARD(d) ((d) == DOS_DEV_MEM || ((d) >= DOS_DEV_MEM2 && (d) <= DOS_DEV_MEM4) || \
                            ((d) >= DOS_DEV_MEM5 && (d) <= DOS_DEV_MEM8))
/* the host disk volumes: DISK: .. DISK4: (14-17), then DISK5: .. DISK8: (22-25); i is 0 .. DOS_DISKS-1 */
#define DOS_DISKS          8
#define DOS_DISK_DEV(i)    ((i) < 4 ? DOS_DEV_DISK + (i) : DOS_DEV_DISK5 + (i) - 4)
#define DOS_DEV_IS_DISK(d) (((d) >= DOS_DEV_DISK && (d) <= DOS_DEV_DISK4) || ((d) >= DOS_DEV_DISK5 && (d) <= DOS_DEV_DISK8))
#define DOS_RAMDISKS       8       /* RAM: and RAM1: ... RAM7: */
#define DOS_RAMDISK_MIN    16384   /* a RAM disk holds at least this many words, */
#define DOS_RAMDISK_MAX    1048576 /* ...and at most this many */
#define DFS_ENTRIES        192     /* directory entries per device */
#define DFS_DIR_START      24      /* first directory word */
#define DFS_ENTRY_WORDS    (DOS_MAX_PATH + 2)    /* words per entry */
#define DFS_DATA_START     (DFS_DIR_START + DFS_ENTRIES * DFS_ENTRY_WORDS)
/* byte-addressed volumes (V32DFS version 2, see mod/byteaddr.c): four
 * bytes to a word. The directory entry packs to DFS_BENTRY_WORDS words
 * (the path in 16, then start and size) and the data area begins at
 * byte DFS_BDATA_START * 4; start and size count BYTES. */
#define DFS_BENTRY_WORDS   18
#define DFS_BDATA_START    (DFS_DIR_START + DFS_ENTRIES * DFS_BENTRY_WORDS)
#define DFS_MAGIC          0x56334446      /* "V3DF" */
#define DOS_BIOS_MAILBOX   0x003FFFFF      /* V32BIOS leaves its ROM volume's address here (BOOT.md) */
#define DOS_BIOSVOL_MAGIC  0x52323356      /* "V32R": the ROM volume's first word */
#define DFS_VERSION        1               /* word-addressed */
#define DFS_VERSION_BYTE   2               /* byte-addressed (BYTEADDR.SYS) */
#define DFS_VERSION_SPACE  5               /* a compressed volume (SPACESAVE.SYS); a V32DFS volume is inside */
#define DFS_VERSION_PART   4               /* a partitioned card, layout v4 (see BOOT.md) */

/* A partitioned memory card (header version 4; docs/BOOT.md): after the
 * header come the BIOS's SETTINGS block, then the BOOT SECTOR (words 22, 23
 * of the header point at it), which holds the partition table and,
 * optionally, a boot image for the BIOS. Each partition of type 1 is a
 * complete V32DFS volume (header, directory, files) that starts at the
 * partition's first word. The card's last 16384 words belong to v32dev's
 * mailbox (type 2): nothing of ours goes there, partitioned or not. */
#define CARD_WORDS         262144          /* a memory card */
#define CARD_V32DEV        16384           /* the v32dev mailbox, at the card's end */
#define CARD_USABLE        (CARD_WORDS - CARD_V32DEV)   /* where our words end */
#define SET_START          24              /* the settings block (partitioned cards) */
#define SET_WORDS          64
#define SET_MAGIC          0x43323356      /* "V32C": the BIOS's settings */
#define BOOT_START         (SET_START + SET_WORDS)      /* the boot sector's first word */
#define BOOT_AREA          4096            /* words reserved for it, at most */
#define BOOT_HEADER        136             /* words before the payload: 8 + the table */
#define BOOT_MAGIC         0x42323356      /* "V32B" */
#define BOOT_FIXED         1               /* boot sector version 1: load at word 2 */
#define BOOT_RELOC         2               /* version 2: relocatable module body */
#define BOOT_PARTS         16              /* entries in the partition table */
#define DOS_VOLUMES        8               /* ...of which V32DOS mounts this many: MEM:, MEM2:..MEM8: */
#define BOOT_PART_AT       8               /* ...which starts at this word */
#define BOOT_PART_WORDS    8               /* ...8 words an entry */
#define PART_NONE          0               /* partition types */
#define PART_DFS           1               /* a V32DFS volume */
#define PART_V32DEV        2               /* reserved for v32dev (nothing of ours) */
#define PART_BOOT          3               /* a boot image area: header (BOOT_IMG_HEADER words) + payload */
#define BOOT_IMG_HEADER    8               /* V32B, version, load, payload words, entry, checksum, 0, 0 */
#define PART_NIX           4               /* a v32nix volume: not V32DFS, never mounted or formatted by V32DOS (docs/PROPOSAL-V32NIX.md VN-1) */
#define PART_BOOT_MIN      1024            /* the smallest boot image area FDISK makes */
#define PART_MIN           16384           /* the smallest volume FDISK makes */
#define PART_FIRST         (BOOT_START + BOOT_AREA)   /* where partitions start */
#define DOS_ST_NOCARD      0       /* device states */
#define DOS_ST_READY       1
#define DOS_ST_BLANK       2
#define DOS_ST_FOREIGN     3
#define DOS_ST_ABSENT      4       /* nothing behind the name */

/* the module file (see tools/v32mod.c): 32-bit words, little-endian, as
 * bytes; it begins with the magic below, the bytes V 3 2 M */
#define MOD_MAGIC          0x4D323356
#define MOD_FORMAT         1
#define MOD_KIND_DRIVER    1       /* main() registers a driver and returns */
#define MOD_KIND_PROGRAM   2       /* main() is the program; os->args is its tail */
#define MOD_KIND_BOOT      3       /* a boot image: runs on its own, no os (SYS) */

/* one directory entry: the file's full path, its start and its size (in
 * the volume's units; -1 is a directory; an empty path is a free entry) */
struct dfs_entry {
    char path[DOS_MAX_PATH];
    int start;
    int size;
};

/* A host disk a driver gives V32DOS (os->disk_register): a store of words, read and written
 * anywhere. It is one V32DFS volume, DISK:, or (version 15) partitioned like a memory card (the same layout v4
 * table, docs/BOOT.md) into up to eight, which take the next free names DISK:..DISK8:. BYTEADDR.SYS and
 * SPACESAVE.SYS serve its volumes. The calls may take frames (V32DEV.SYS asks a host through the memory card). */
struct dos_disk {
    char *name;                 /* where it comes from, for messages: "v32dev channel 0" */
    int   words;                /* its size in words */
    int   readonly;             /* 1: it cannot be written (FORMAT, COPY to it fail) */
    int   id;                   /* the driver's own number for it (V32DEV.SYS: the channel) */
    int  (*read)(int id, int *dst, int off, int n);     /* n words from word `off` of the disk; 1 if done, 0 if not */
    int  (*write)(int id, int *src, int off, int n);    /* ...and written; 1 if done (and safe), 0 if not */
};

/* A driver is a struct of function pointers. The storage layer and
 * CONFIG.SYS reach a driver only through it (see src/driver.c). Fields that
 * do not apply to a driver stay 0 / NULL and are never called. */
struct dos_driver {
    char *name;         /* its file name, as on a DEVICE= line: "BYTEADDR.SYS" */
    char *command;      /* the prompt command that talks to it, "" for none */
    char *unit;         /* what a unit of the volume is called, for messages */
    int   format;       /* the V32DFS version word it reads and writes */
    int   per_word;     /* units in a word of the device */
    int   data_start;   /* first unit of the data area */
    int   loaded;       /* DEVICE= or its command switched it on */
    int   present;      /* its code is here (0: a placeholder for a driver
                           whose file has not been loaded yet) */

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

    /* version 7: a LAYER driver (SPACESAVE.SYS) owns a volume's whole logical
     * space instead of a file format: the volume (`format` is its header
     * version) holds a normal V32DFS volume of its own, which the storage
     * layer reads and writes through these. A layer driver leaves read, write,
     * read_dir and write_dir NULL. The functions reach the card with card_read
     * and card_write (the volume's place: part_base, part_span). */
    int  (*layer_open)(int device);         /* attach to the volume: its logical size in
                                               words, or 0 if it is not sound */
    void (*layer_close)(int device);
    int  (*layer_make)(int device, int ratio);   /* lay a new, empty one out (the system has
                                               written words 0..23): 1 if done */
    void (*layer_read)(int device, int *dst, int off, int n);
    int  (*layer_write)(int device, int *src, int off, int n);   /* 0: the card is full */
    int  (*layer_free)(int device);         /* words that can probably still be written */

    /* version 12: called by the shell before each prompt (a loaded driver only); it must be quick and
     * print only when something changed. V32DEV.SYS watches its host disks with it. NULL: none. */
    void (*poll)(void);

    /* version 13: a layer driver may keep written data in memory. layer_sync(device) stores it and returns 0 if the
     * card had no room for some of it. The file system calls it when a file is closed and the driver's poll before
     * each prompt; NULL: the layer writes at once. */
    int  (*layer_sync)(int device);

    /* version 13: commit directory entry i of dfs_dir[device] only (write_dir does all of them). The file system
     * writes just the entries that changed since the directory was read or written; NULL: write_dir does it all. */
    void (*write_entry)(int device, int i);
};

/* a function a program hands to V32DOS (os->set_pump) */
typedef void (*dos_hook)(void);

/* The table the loader gives a module: V32DOS's side of the bargain. */
struct dos_api {
    int   version;                          /* DOSAPI_VERSION */
    char *args;                             /* a program's command tail */

    /* the screen */
    void (*puts)(char *s);                  /* a string */
    void (*putc)(int c);                    /* one character */
    void (*putd)(int n);                    /* a decimal number */
    /* memory */
    void *(*malloc)(int words);
    void (*free)(void *p);
    /* strings (see V32DOS.c) */
    int  (*upch)(int c);
    int  (*streq)(char *a, char *b);
    int  (*slen)(char *s);
    void (*scopy)(char *dst, char *src);
    void (*sappend)(char *dst, char *src);
    /* the devices */
    void (*dfs_wread)(int device, char *buf, int off, int n);   /* raw words */
    void (*dfs_wwrite)(int device, char *buf, int off, int n);
    char *(*dfs_devname)(int device);
    char *(*dfs_unit)(int device);
    void (*dfs_driver_changed)(int at_boot);
    int  (*dos_dev_by_name)(char *name);
    int  *state;                            /* dfs_state[DOS_DEVICES] */
    int  *locked;                           /* dfs_locked[DOS_DEVICES] */
    /* drivers */
    int  (*driver_register)(struct dos_driver *d);
    int  (*driver_load)(struct dos_driver *d, char *args);
    /* files: whole-file open/read/write like a C program's */
    int  (*fopen)(char *name, int writing); /* a handle, or < 0 */
    int  (*fgetc)(int h);                   /* a character, or < 0 at the end */
    int  (*fputc)(int h, int c);
    int  (*fclose)(int h);
    void (*print_error)(void);              /* say why the last call failed */
    void (*flush)(void);                    /* make the screen current */

    /* version 2: what the simple commands need */
    char *dos_version;                      /* "20261213-dev" */
    void (*cls)(void);                      /* clear the screen */
    void (*get_time)(int *tm);              /* year, month, day, hour, minute, second */
    int  (*mkdir)(char *name);              /* < 0: failed (print_error says why) */
    int  (*rmdir)(char *name);
    int  (*rename)(char *oldname, char *newname);
    int  (*drive)(void);                    /* the current device */
    int  (*drive_usable)(int device);       /* 1, or 0 after saying why not */
    int  (*free_units)(int device);         /* free words or bytes, as dfs_unit says */
    int  (*total_units)(int device);
    int  (*data_start)(int device);
    char *(*comma_num)(int n, char *out);   /* 1,234,567 */

    /* version 3: paths, wildcards and directories, for DIR, COPY, DEL */
    int  (*parse_path)(char *out, int *device, char *given);  /* 0 on error */
    int  (*find)(int device, char *path);                     /* entry index, or -1 */
    char *(*volume)(int device);                              /* the volume's name */
    void (*path_last)(char *path, char *name);                /* last component */
    int  (*path_list_child)(char *entry, char *dirpath, char *name);
    int  (*wild_match)(char *pat, char *name);                /* * and ? */
    void (*split_wild)(char *tail, char *dirpart, char *comp);
    void (*ljust)(char *dst, char *src, int width);
    void (*rjust)(char *dst, char *src, int width);
    int  (*writable)(int device);                             /* 0: print_error says why */
    void (*write_dir)(int device);                            /* commit dfs_dir[device] */
    int  (*delete)(char *name);                               /* < 0 on error */

    /* version 4: partitions, the boot sector, the raw card */
    struct dfs_entry **dirs;                /* dirs[device]: any device (dir[] holds four) */
    int  (*card_present)(void);             /* a memory card is in the slot */
    void (*card_read)(char *buf, int off, int n);    /* words of the whole card, */
    void (*card_write)(char *buf, int off, int n);   /* not of one volume        */
    int  (*part_base)(int device);          /* first card word of the volume */
    int  (*part_span)(int device);          /* its length in words */
    void (*remount)(void);                  /* read the card's layout again */

    /* version 5: the keyboard, the screen and the clock, for programs that
     * talk to the user (an editor, a game, an interpreter) */
    int  (*getkey)(void);                   /* wait for a key: a character, or a DOS_KEY_* code */
    int  (*keyhit)(void);                   /* that key if one is waiting, else -1; never waits */
    int  (*getline)(char *buf, int max);    /* read and echo a line (backspace edits, ESC
                                               clears; the newline is echoed too); buf holds
                                               at most max-1 characters; returns the length */
    void (*frame)(void);                    /* show the screen, then wait for the next frame */
    int  (*ticks)(void);                    /* frames since power on, 60 a second */
    void (*term_goto)(int row, int col);    /* where puts / putc write next */
    void (*term_attr)(int attr);            /* DOS_ATTR_REVERSE | DOS_INK(n), for what follows */
    void (*term_set)(int row, int col, int cell);       /* a cell: char | attr */
    int  (*term_get)(int row, int col);
    void (*term_text)(int row, int col, char *s, int attr);   /* a string, no wrapping */
    void (*term_fill)(int row, int col, int h, int w, int cell);
    int  (*exists)(char *path);             /* is there a file (not a directory) of that name */

    /* version 6: RAM disks come and go. A RAM disk is DOS_DEV_RAM or DOS_DEV_RAM1..7; state[]
     * says whether it exists (DOS_ST_ABSENT: no). A new one is a blank volume the system formats
     * (as a word- or byte-addressed volume, as the driver wants) before it returns. */
    int  (*ramdisk_create)(int device, int words);   /* make it (device < 0: the first free
                                               one), or make it again, empty, with another size;
                                               the device number, or -1 (print_error says why) */
    int  (*ramdisk_remove)(int device);     /* 1, or 0 (print_error): not while a file is open on it
                                               or while it is the current drive */
    int  (*ramdisk_words)(int device);      /* its size in words; 0: there is none */
    int  (*is_ram)(int device);             /* is this device number a RAM disk (made or not) */

    /* version 8: the heap, for MEM. total: words in the heap region; used and free: words in
     * blocks in use and in free blocks (block headers are in neither: the three need not add up);
     * largest: the biggest block malloc could hand out now; start, end: the region's first and last
     * word address. Any pointer may be 0. */
    void (*heap_info)(int *start, int *end, int *used, int *freew, int *largest);

    /* version 8: what an installer (SETUP) needs. partition: lay the memory card out as count
     * volumes (0: one plain volume) of size[i] words (0: an equal share), mode[i] 1 for byte
     * addressing (BYTEADDR.SYS must be on), and format them all; 1, or 0 when the sizes do not
     * fit. format: FORMAT a volume of the card or a RAM disk; mode 1 byte-addressed, 0 word,
     * -1 as the driver chooses; space n (2 to 6) compressed at n:1, 0 plain, -1 as it is;
     * 1 when it is READY after, else 0 with print_error saying why. device_line: the value of
     * a CONFIG.SYS DEVICE= line (a driver and its arguments): 1 when the driver is on.
     * boot_device: where this session booted from. in_bios: V32DOS runs from the BIOS ROM. */
    int  (*partition)(int count, int *size, int *mode);
    int  (*format)(int device, int mode, int space);
    int  (*device_line)(char *value);
    int  (*boot_device)(void);
    int  (*in_bios)(void);

    /* version 9: the exit status and the colours. set_errorlevel: what IF ERRORLEVEL n sees
     * after the program (0 is success; V32DOS clears it before each command and sets 1 when a
     * command prints an error). term_color: the colour (DOS_RGB form) of ink 0-15, e.g.
     * DOS_INK(3) is yellow; term_paper: set the colour of the screen's background (a DOS_RGB
     * colour; -1 only asks) and return the old one. The screen is repainted; clear it (cls) to
     * fill it with the new paper. V32DOS puts the old paper back when the program ends. */
    void (*set_errorlevel)(int n);
    int  (*term_color)(int ink);
    int  (*term_paper)(int color);

    /* version 10: what the commands that used to be built into the cartridge need (FORMAT, FDISK,
     * KBD, EDIT, BASIC; they are program files now).
     *   driver_serving: is a driver on for this device? what 0: the one that gives the volume its
     *     addressing (BYTEADDR.SYS), 1: the compression layer (SPACESAVE.SYS), 2: the volume is a
     *     compressed one now (a layer is attached). 1 or 0.
     *   last_error: why the last file or device call failed, a DOS_ERR_* code (print_error says it in words).
     *   fsize: the size of the file open on handle h, in characters (one to a word, or four to a word on a
     *     byte-addressed volume: what fgetc will return before the end).
     *   show_devices: print the list of devices FDISK and the boot banner show.
     *   kbd_port: the gamepad port of the v32kbd keyboard; port 0-3 switches to it, -1 only asks; returns
     *     the port. kbd_connected: is a v32kbd device on it (0: the on-screen keyboard is in use).
     *   kbd_poll: read the keyboard device now (it offers one event a frame, and must be read every
     *     frame or events are lost); keys wait for getkey and keyhit. A program that does long work
     *     between keyhit calls (BASIC between lines) calls it now and then.
     *   set_pump: fn is called whenever the keyboard is polled and the program waits for a frame (BASIC
     *     keeps its music going with it); 0 removes it. A program must remove it before it ends.
     *   For a program that draws pixels beneath the text (BASIC's SCREEN 9): term_ink sets the colour of
     *     ink 0-15 (a DOS_RGB colour; -1 only asks) and returns the old one, with no repaint; term_paper_set
     *     sets the paper the same way (term_paper, version 9, repaints the text); term_redraw repaints all
     *     text; term_text_blank empties every cell without drawing it, so the picture shows; term_text_repaint
     *     draws the cells that hold a character again, over a picture that was redrawn.
     *   tone_sound: where the square-wave sound that PLAY, SOUND and BEEP pitch lives. Returns the sound
     *     number to select (the cartridge's, or -1: the BIOS's); *loop_start and *loop_end are the loop. */
    int  (*driver_serving)(int device, int what);
    int  (*last_error)(void);
    int  (*fsize)(int h);
    void (*show_devices)(void);
    int  (*kbd_port)(int port);
    int  (*kbd_connected)(void);
    void (*kbd_poll)(void);
    void (*set_pump)(dos_hook fn);
    int  (*term_ink)(int ink, int color);
    int  (*term_paper_set)(int color);
    void (*term_redraw)(void);
    void (*term_text_blank)(void);
    void (*term_text_repaint)(void);
    int  (*tone_sound)(int *loop_start, int *loop_end);

    /* version 11: DISK:. disk_register makes DISK: (or DISK2: .. DISK8:; a partitioned disk, several) out of `d` and mounts the
     * volume on it: the device number, or -1 when all four are taken (the disk must stay valid until
     * disk_remove). disk_remove takes it away (not while a file is open on it or it is the current
     * drive: 0, else 1). disk_device finds the device a `struct dos_disk` was registered as (-1: none).
     * disk_remount reads the volume's directory again (the host swapped the image). */
    int  (*disk_register)(struct dos_disk *d);
    int  (*disk_remove)(int device);
    int  (*disk_device)(struct dos_disk *d);
    int  (*disk_remount)(int device);       /* (version 15) the first volume it is now, -1 when none */

    /* version 12: redirection and pipes (`prog < file`, `a | prog`). stdin_redirected: 1 while the
     * program's input is a file or a pipe, not the keyboard. Then getline returns -1 at the end of
     * the input (a last line without a line end is still returned first) and does not echo; getkey
     * and keyhit are not for such input. Output needs nothing: puts and putc already follow the
     * redirection of the line the program was started from; output_is_screen says whether that is
     * the screen (1) or a file, a pipe or NUL (0). getkey_tty waits for a key of the keyboard
     * itself, whatever the input is (MORE asks with it). */
    int  (*stdin_redirected)(void);
    int  (*output_is_screen)(void);
    int  (*getkey_tty)(void);

    /* version 14: breakhit: 1 once after Ctrl-C was pressed (it reads the keyboard first), else 0. A program
     * that works for a long time asks now and then and stops when it says 1; getkey and getline see Ctrl-C
     * as the key 3 (ETX). Ctrl-C is never typed, never queued as a key, and clears when a program starts. */
    int  (*breakhit)(void);

    /* version 15: host disks with partitions and compression.
     *   media_read / media_write: words of the volume's own storage, below any compression layer: a card
     *     volume's words on the card, a host disk volume's words on the disk. off counts from the volume's
     *     first word (SPACESAVE.SYS reads and writes its clusters with them). 1 if done, 0 if not.
     *   disk_volumes: the volumes of the host disk that `device` is one of (DISK: .. DISK8:), in table order,
     *     into devs[] (8 at most); their number, 0 when device is not a host disk volume.
     *   disk_partition: lay the host disk of `device` out again, as the card's `partition` does: count volumes
     *     (0: one plain volume) of size[i] words (0: an equal share) with mode[i] 1 for byte addressing (mode[i]
     *     2: not a volume but a boot image area of size[i] words, PART_BOOT; there can be one; mode[i] 3: not a V32DFS
     *     volume but a v32nix volume of size[i] words, PART_NIX, left blank (its first 1024 words are cleared)), all
     *     formatted. 1, or 0 with print_error saying why (a file is open on one of them, no BYTEADDR.SYS ...).
     *   disk_layout: how the host disk of `device` is laid out: 0 plain, 1 partitioned (the boot sector's first
     *     BOOT_HEADER words in bs[], its size in *bootsz), -1 a damaged table; *total is the disk's size in words. */
    int  (*media_read)(int device, int *dst, int off, int n);
    int  (*media_write)(int device, int *src, int off, int n);
    int  (*disk_volumes)(int device, int *devs);
    int  (*disk_partition)(int device, int count, int *size, int *mode);
    int  (*disk_layout)(int device, int *bs, int *bootsz, int *total);

    /* version 16: the whole host disk, below the volumes.
     *   disk_read / disk_write: n words from word `off` of the host disk that `device` is a volume of, counted
     *     from the disk's first word (the card header, the boot sector and the boot image areas are there, as
     *     on a memory card). Meant for SYS: the volumes and their directories are not told, so keep out of
     *     them. 1 if done, 0 if not (not a host disk, read-only, out of range, the host did not answer). */
    int  (*disk_read)(int device, int *dst, int off, int n);
    int  (*disk_write)(int device, int *src, int off, int n);

    /* version 17: file data by the unit, and the disk's voice (CHKDSK, DEFRAG).
     *   unit_read / unit_write: n units (words, or bytes on a byte-addressed volume) of file data from unit `off`
     *     of the volume, through whatever driver or compression layer serves it; one unit to a word of the
     *     buffer, as a file's characters are. `off` counts from the volume's first unit, so the data area
     *     starts at data_start(device). 1 if done, 0 if not (a range outside the volume, or a read-only device).
     *     A directory entry's start and size are in these units. Write the entry (write_dir) only after its data
     *     is in place: a file is found where its entry says.
     *   volume_sync: store what a compressed volume still holds in memory (a no-op elsewhere). 1 stored, 0 not (the card is
     *     full); a kernel before 20261122 returned nothing. unit_write is 0 too when a compressed volume could not take it.
     *   hdd_sound: the hard-drive sounds (src/hdd.c): 1 on, 0 off, -1 only asks; returns what it was.
     *   (An unknown member of a newer table is simply not there for a module built for an older version.) */
    int  (*unit_read)(int device, int *dst, int off, int n);
    int  (*unit_write)(int device, int *src, int off, int n);
    int  (*volume_sync)(int device);
    int  (*hdd_sound)(int on);

    /* version 19: a program that runs another command (CC runs ASM). DOSAPI_MIN_VERSION stays 15.
     *   exec: run `line` as if it had been typed at the prompt (path search, redirection, batch files and all);
     *     the line is at most DOS_LINE_MAX characters. Returns the errorlevel the command left (0 success, 1 the
     *     command printed an error or failed). The caller's own arguments (os->args) and errorlevel are
     *     unchanged afterwards. The command may be a program module, which is loaded next to the caller.
     *     A line that is too long is not run (1). Do not call it from a program whose own output is piped while the
     *     line has a pipe of its own: the two would share the shell's temporary file.
     *   A module larger than 65536 words (the limit up to version 18) is a module built for version 19: an older
     *   V32DOS refuses it as "bad module header" or "needs a newer V32DOS". */
    int  (*exec)(char *line);

    /* version 20: games (src/game.c, tutorial chapter 23). DOSAPI_MIN_VERSION stays 15.
     *   gfx_begin: the screen becomes the program's: the text on it is put away and the screen is black. 1.
     *   gfx_end: the text screen comes back as it was, the cursor where it was. A program that ends without it
     *     gets it anyway (and its tones stop).
     *   gfx_clear, gfx_rect: the whole screen, or a filled rectangle x, y, w, h in pixels (640 x 360, 0,0 top left), in
     *     a colour: 0..15, the text screen's 16 colours, or DOS_RGB(r, g, b) (negative: its alpha byte is set).
     *   gfx_text: a string in the BIOS font at pixel x, y; a character is 10 x 20 pixels times scale (1, 2, 3...).
     *   Drawing goes to the GPU at once and stays on the screen until drawn over; frame() shows the frame and waits for
     *   the next one, 60 a second. Past the GPU's pixel budget for a frame, a draw is dropped.
     *   pad: the buttons held on gamepad port 0..3, bit DOS_PAD_* each; -1 when nothing is connected there. The port of
     *     the v32kbd keyboard reads as the keyboard: arrows or WASD, Space/Z/J = A, X/K = B, Esc/V/I = Y, Enter/P = START (game.c).
     *   pad_frames: for how many frames button DOS_PAD_* has been held: 0 up, 1 the frame it was pressed.
     *   sound: a square-wave tone of hz on channel 0..3 for `frames` frames (0: until stopped); hz 0 stops it.
     *   rnd: a random number from 0 to n-1 (n <= 0: any non-negative number), from the console's generator. */
    int  (*gfx_begin)(void);
    void (*gfx_end)(void);
    void (*gfx_clear)(int color);
    void (*gfx_rect)(int x, int y, int w, int h, int color);
    void (*gfx_text)(int x, int y, char *s, int color, int scale);
    int  (*pad)(int port);
    int  (*pad_frames)(int port, int button);
    void (*sound)(int channel, int hz, int frames);
    int  (*rnd)(int n);
};

/* os->pad's bits, os->pad_frames's buttons (the numbering of v32basic's PAD and of V32DOS BASIC's) */
#define DOS_PAD_LEFT     0
#define DOS_PAD_RIGHT    1
#define DOS_PAD_UP       2
#define DOS_PAD_DOWN     3
#define DOS_PAD_A        4
#define DOS_PAD_B        5
#define DOS_PAD_X        6
#define DOS_PAD_Y        7
#define DOS_PAD_L        8
#define DOS_PAD_R        9
#define DOS_PAD_START    10
#define DOS_PAD_BUTTONS  11

#define DOS_SCREEN_W     640
#define DOS_SCREEN_H     360

#define DOS_RGB(r, g, b)   (0xFF000000 + ((b) << 16) + ((g) << 8) + (r))   /* 0-255 each */

#endif
