/* ****************************************************************************
 *  dosapi.h -- what V32DOS and its loadable modules share. Included by
 *  v32dos.c and by every module source (through dosmod.h).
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
 *  sides. The table only ever GROWS at its end, and `version` says how
 *  much of it there is: a module built for version N runs on any later one.
 * ****************************************************************************/

#ifndef DOSAPI_H
#define DOSAPI_H

#define DOSAPI_VERSION     3

#define DOS_LINE_MAX       96      /* longest command line */
#define DOS_MAX_PATH       63      /* longest full path, in characters */
#define DOS_DEVICES        4       /* MEM: RAM: CART: BIOS: */
#define DOS_DEV_MEM        0       /* the memory card */
#define DOS_DEV_RAM        1       /* the RAM disk */
#define DOS_DEV_CART       2       /* the cartridge (read-only) */
#define DOS_DEV_BIOS       3       /* the BIOS area (not mounted) */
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
#define DFS_VERSION        1               /* word-addressed */
#define DFS_VERSION_BYTE   2               /* byte-addressed (BYTEADDR.SYS) */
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

/* one directory entry: the file's full path, its start and its size (in
 * the volume's units; -1 is a directory; an empty path is a free entry) */
struct dfs_entry {
    char path[DOS_MAX_PATH];
    int start;
    int size;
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
};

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
    /* strings (see v32dos.c) */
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
    struct dfs_entry *dir[DOS_DEVICES];     /* dfs_dir[device] */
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
    char *dos_version;                      /* "2026.10.19" */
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
};

#endif
