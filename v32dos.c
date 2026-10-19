/* ****************************************************************************
 *  v32dos.c -- V32DOS: a DOS for the Vircon32 fantasy console.
 *
 *  A DOS-style command shell that runs as an ordinary Vircon32 cartridge
 *  ROM:
 *
 *    - the screen is v32term's 80x24 text terminal (the BIOS font),
 *    - input comes from a v32kbd device -- a USB keyboard the console
 *      sees as a gamepad, through the v32io project's protocol (strobe
 *      bits 0-1, press/release bits 2-3, 7-bit key code in bits 4-10,
 *      read on EVERY frame), by default on gamepad port 2 ("Gamepad 3"
 *      in the emulator's menus), changeable with the KBD command. With
 *      no v32io device the gamepad on-screen keyboard is used instead,
 *      so the shell still works with a plain controller;
 *    - storage is four DEVICES, one directory format (V32DFS). Device
 *      names are case-insensitive, with short aliases:
 *        MEM:  (M:, MEMCARD:) the memory card, kept between sessions
 *        RAM:  (R:)           a RAM disk, empty at every power on
 *        CART: (C:)           this cartridge, read-only: an install
 *                             disk with starter files to COPY to MEM:
 *        BIOS: (B:)           recognized, but not mounted
 *      All writable devices have DOS-style directories (CD MD RD). The
 *      session starts on the boot device: MEM: when a formatted card is
 *      ready, else CART:. An AUTOEXEC.BAT in the boot device's root is
 *      run at boot, so the cartridge can explain itself the first time
 *      and the card can take over once the user has copied the starter
 *      files across.
 *
 *  Boot: CONFIG.SYS in the boot device's root is read first (src/config.c);
 *  its DEVICE=BYTEADDR.SYS line switches on byte addressing (src/byteaddr.c):
 *  MEM: and RAM: volumes prepared from then on store four bytes to a word.
 *
 *  Commands: CLS DIR CD MD RD TYPE EDIT BASIC COPY DEL REN FREE FORMAT
 *            FDISK BYTEADDR DATE TIME ECHO KBD VER HELP EXIT (the up arrow
 *            recalls command history; a device name typed alone
 *            switches devices; BASIC runs a .BAS program).
 *
 *  Build: one translation unit, in C, through v32c++'s C mode. v32c++
 *  expands the program's own #include lines, so the src/*.c files
 *  below must sit in a src directory next to this file:
 *
 *      v32c++ -I <v32c++>/libc v32dos.c
 *
 *  (the #include <v32libc.c> below pulls in the terminal, printf,
 *  malloc, the time functions and the on-screen keyboard), then compile
 *  the generated Vircon32 C with the Vircon32 C compiler and
 *  assemble/pack the cartridge with the standard Vircon32 tools,
 *  exactly as for any other v32c++ program. The cart-packing XML is
 *  generated for you.
 *
 *  Keyboard needs the v32io USB adapter or a modified emulator with the
 *  v32kbd device; see the v32io project.
 * ****************************************************************************/

/* The SDK's own math.h brings sin, cos, tan, sqrt, atan2... (needed by the
 * BASIC interpreter). v32c++ does not expand SDK headers: the line below is
 * a pass-through, resolved by the Vircon32 C compiler when it compiles the
 * generated program. Nothing else is needed: v32libc.c's abs() is a macro
 * for its own v32_abs(), so it does not collide with the SDK's. (Do not
 * build with -D MATH_H: v32c++ writes -D definitions ahead of the
 * generated program's #includes, and math.h would then skip itself.) */
#include "math.h"
#include <v32libc.c>

/* the one sound in the cart: a square wave that PLAY/SOUND/BEEP pitch (src/snd.c) */
#sound SND_TONE "assets/tone.wav"

/* ---- configuration ------------------------------------------------------ */

#define DOS_VERSION        "2026.10.19"
#define DOS_KBD_PORT       2       /* default v32kbd gamepad port (0-3) */
#define DOS_KBD_QUEUE      64      /* queued key events */
#define DOS_LINE_MAX       96      /* longest command line */
#define DOS_HISTORY        16      /* remembered commands */
#define DOS_MAX_PATH       63      /* longest full path, in characters */
#define DOS_MAX_OPEN       4       /* files open at once */
#define DOS_DEVICES        4       /* MEM: RAM: CART: BIOS: */
#define DOS_DEV_MEM        0       /* the memory card */
#define DOS_DEV_RAM        1       /* the RAM disk */
#define DOS_DEV_CART       2       /* the cartridge (read-only) */
#define DOS_DEV_BIOS       3       /* the BIOS area (not mounted) */
#define DFS_ENTRIES        192     /* directory entries per device */
#define DFS_DIR_START      24      /* first directory word */
#define DFS_ENTRY_WORDS    (DOS_MAX_PATH + 2)    /* words per entry */
#define DFS_DATA_START     (DFS_DIR_START + DFS_ENTRIES * DFS_ENTRY_WORDS)
/* byte-addressed volumes (V32DFS version 2, see src/byteaddr.c): four
 * bytes to a word. The directory entry packs to DFS_BENTRY_WORDS words
 * (the path in 16, then start and size) and the data area begins at
 * byte DFS_BDATA_START * 4; start and size count BYTES. */
#define DFS_BENTRY_WORDS   18
#define DFS_BDATA_START    (DFS_DIR_START + DFS_ENTRIES * DFS_BENTRY_WORDS)
#define CFG_MAX            1536    /* longest CONFIG.SYS, in characters */
#define DOS_CARD_WORDS     262144  /* memory card size, in words */
#define DOS_RAMDISK_WORDS  131072  /* RAM disk size, in words */
#define DOS_ST_NOCARD      0       /* device states */
#define DOS_ST_READY       1
#define DOS_ST_BLANK       2
#define DOS_ST_FOREIGN     3
#define DOS_ST_ABSENT      4       /* nothing behind the name */
#define DOS_ERR_NONE       0       /* what dos_errno can hold */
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
#define ED_MAX             16384   /* editor buffer, in words */
#define ED_ROWS            23      /* editor text rows (24th is the bar) */

/* ---- small string helpers ------------------------------------------------
 * (plain, no printf field widths: the libc's printf is kept to %s %d %c) */

static int upch(int c)
{
    if (c >= 'a' && c <= 'z')
        return c - 32;
    return c;
}

static void scopy(char *dst, char *src)
{
    int i = 0;

    while (src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void sappend(char *dst, char *src)
{
    while (*dst != '\0')
        dst++;
    while (*src != '\0') {
        *dst = *src;
        dst++;
        src++;
    }
    *dst = '\0';
}

static int streq(char *a, char *b)
{
    int i;

    for (i = 0; a[i] != '\0' && b[i] != '\0'; i++)
        if (a[i] != b[i])
            return 0;
    return a[i] == b[i];
}

static int slen(char *s)
{
    int i = 0;

    while (s[i] != '\0')
        i++;
    return i;
}

/* A decimal number with thousands separators, into out. */
static char *comma_num(int n, char *out)
{
    char *p = out;
    int digits[12];
    int nd = 0, k, i;

    if (n < 0) {
        *p = '-';
        p++;
        n = -n;
    }
    if (n == 0)
        digits[nd++] = 0;
    while (n > 0) {
        digits[nd++] = n % 10;
        n /= 10;
    }
    k = nd;
    for (i = 0; i < nd; i++) {
        *p = '0' + digits[nd - 1 - i];
        p++;
        k--;
        if (k > 0 && k % 3 == 0) {
            *p = ',';
            p++;
        }
    }
    *p = '\0';
    return out;
}

static void ljust(char *dst, char *src, int width)
{
    int len, i;

    len = slen(src);
    if (len > width)
        len = width;
    for (i = 0; i < len; i++)
        dst[i] = src[i];
    for (i = len; i < width; i++)
        dst[i] = ' ';
    dst[width] = '\0';
}

static void rjust(char *dst, char *src, int width)
{
    int len, pad, i;

    len = slen(src);
    if (len >= width) {
        scopy(dst, src);
        return;
    }
    pad = width - len;
    for (i = 0; i < pad; i++)
        dst[i] = ' ';
    scopy(dst + pad, src);
}

/* DOS-style wildcard match: '*' matches any run, '?' one character. */
static int wild_match(char *pat, char *name)
{
    int p = 0, n = 0, star = -1, mark = 0;

    while (name[n] != '\0') {
        if (pat[p] == '*') {
            star = p;
            p++;
            mark = n;
        } else if (pat[p] == '?' || pat[p] == name[n]) {
            p++;
            n++;
        } else if (star >= 0) {
            p = star + 1;
            mark++;
            n = mark;
        } else {
            return 0;
        }
    }
    while (pat[p] == '*')
        p++;
    return pat[p] == '\0';
}

/* ---- the rest of V32DOS, in one translation unit -------------------------- */

#include "src/io.c"      /* the v32kbd keyboard and the OSK fallback */
#include "src/driver.c"  /* the driver table: storage drivers register here */
#include "src/fs.c"      /* the devices, directories, files */
#include "src/byteaddr.c" /* BYTEADDR.SYS: four bytes to a word on MEM: and RAM: */
#include "src/config.c"  /* CONFIG.SYS: read at boot, loads the drivers */
#include "src/edit.c"    /* the screen editor */
#include "src/gfx.c"     /* the pixel screen behind BASIC's graphics statements */
#include "src/snd.c"     /* PLAY, SOUND, BEEP: the square-wave tone player */
#include "src/basic.c"   /* the BASIC interpreter */
#include "src/cmds.c"    /* the commands */

/* ---- command line reading, with history ---------------------------------- */

static char history[DOS_HISTORY][DOS_LINE_MAX];
static int hist_count = 0;
static char hist_draft[DOS_LINE_MAX];

static void dos_erase_line(int i)
{
    while (i > 0) {
        i--;
        v32term_puts("\b \b");
    }
}

static void dos_getline(char *buf)
{
    int i = 0;
    int c;
    int nav;

    buf[0] = '\0';
    hist_draft[0] = '\0';
    nav = hist_count;

    for (;;) {
        c = dos_raw_key();
        if (c == 13 || c == 10)
            break;                          /* enter: done */
        if (c == 8 || c == 127) {           /* backspace / delete */
            if (i > 0) {
                i--;
                v32term_puts("\b \b");
                buf[i] = '\0';
            }
            continue;
        }
        if (c == 27) {                      /* escape: clear the line */
            dos_erase_line(i);
            i = 0;
            buf[0] = '\0';
            continue;
        }
        if (c == 1) {                       /* up: previous command */
            if (nav > 0) {
                if (nav == hist_count)
                    scopy(hist_draft, buf);
                nav--;
                dos_erase_line(i);
                if (nav == hist_count)
                    scopy(buf, hist_draft);
                else
                    scopy(buf, history[nav % DOS_HISTORY]);
                v32term_puts(buf);
                i = slen(buf);
            }
            continue;
        }
        if (c == 2) {                       /* down: next command */
            if (nav < hist_count) {
                nav++;
                dos_erase_line(i);
                if (nav == hist_count)
                    scopy(buf, hist_draft);
                else
                    scopy(buf, history[nav % DOS_HISTORY]);
                v32term_puts(buf);
                i = slen(buf);
            }
            continue;
        }
        if (c == 9)
            c = ' ';                        /* tab: a space */
        if (c >= 32 && c < 127 && i < DOS_LINE_MAX - 1) {
            buf[i] = c;
            i++;
            buf[i] = '\0';
            v32term_putc(c);
        }
    }
    buf[i] = '\0';
    if (i > 0) {
        if (hist_count == 0 ||
            !streq(history[(hist_count - 1) % DOS_HISTORY], buf)) {
            scopy(history[hist_count % DOS_HISTORY], buf);
            hist_count++;
        }
    }
}

static void dos_print_prompt(void)
{
    char cwd[DOS_MAX_PATH + 12];

    dos_show_cwd(cwd);
    v32term_puts(cwd);
    v32term_puts(">");
}

/* ---- the command dispatcher ---------------------------------------------- */

static void execute_line(char *line)
{
    char cmd[32];
    char tail[DOS_LINE_MAX];
    int i, j;

    i = 0;
    while (line[i] == ' ' || line[i] == '\t')
        i++;
    if (line[i] == '\0')
        return;
    j = 0;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' && j < 31) {
        cmd[j] = upch(line[i]);
        j++;
        i++;
    }
    cmd[j] = '\0';
    while (line[i] == ' ' || line[i] == '\t')
        i++;
    j = 0;
    while (line[i] != '\0' && j < DOS_LINE_MAX - 1) {
        tail[j] = line[i];
        j++;
        i++;
    }
    tail[j] = '\0';

    if (streq(cmd, "HELP") || streq(cmd, "?"))
        cmd_help();
    else if (streq(cmd, "CLS"))
        cmd_cls();
    else if (streq(cmd, "DIR"))
        cmd_dir(tail);
    else if (streq(cmd, "CD") || streq(cmd, "CHDIR"))
        cmd_cd(tail);
    else if (streq(cmd, "MD") || streq(cmd, "MKDIR"))
        cmd_md(tail);
    else if (streq(cmd, "RD") || streq(cmd, "RMDIR"))
        cmd_rd(tail);
    else if (streq(cmd, "TYPE"))
        cmd_type(tail);
    else if (streq(cmd, "COPY"))
        cmd_copy(tail);
    else if (streq(cmd, "DEL") || streq(cmd, "ERASE"))
        cmd_del(tail);
    else if (streq(cmd, "REN"))
        cmd_ren(tail);
    else if (streq(cmd, "EDIT"))
        cmd_edit(tail);
    else if (streq(cmd, "FREE"))
        cmd_free();
    else if (streq(cmd, "FORMAT"))
        cmd_format(tail);
    else if (streq(cmd, "FDISK"))
        cmd_fdisk();
    else if (streq(cmd, "DATE"))
        cmd_date();
    else if (streq(cmd, "TIME"))
        cmd_time();
    else if (streq(cmd, "VER"))
        cmd_ver();
    else if (streq(cmd, "ECHO"))
        cmd_echo(tail);
    else if (streq(cmd, "KBD"))
        cmd_kbd(tail);
    else if (dos_driver_command(cmd, tail)) {
        /* a driver's own command (BYTEADDR): done */
    }
    else if (streq(cmd, "BASIC"))
        cmd_basic(tail);
    else if (tail[0] == '\0' && cmd[0] != '\0' &&
             cmd[slen(cmd) - 1] == ':') {
        /* a bare device name (MEM:, C:, CART:...) switches devices */
        if (dos_setcwd(cmd) < 0)
            dos_print_error();
    } else if (streq(cmd, "EXIT")) {
        printf("Leaving V32DOS...\n");
        v32term_flush();
        exit(0);
    } else
        printf("Bad command or file name\n");
}

/* An AUTOEXEC.BAT in the boot device's root is run at boot, its lines
 * echoed and executed as if typed. */
static void run_autoexec(void)
{
    char path[DOS_MAX_PATH + 16];
    char line[DOS_LINE_MAX];
    int h, c, i = 0;

    scopy(path, dfs_devname(dos_boot_dev));
    sappend(path, "\\AUTOEXEC.BAT");
    h = dos_fopen(path, 0);
    if (h < 0)
        return;
    for (;;) {
        c = dos_fgetc(h);
        if (c < 0) {
            line[i] = '\0';
            if (i > 0) {
                v32term_puts(line);
                v32term_putc('\n');
                v32term_flush();
                execute_line(line);
            }
            break;
        }
        c &= 255;
        if (c == 13)
            continue;
        if (c == 10) {
            line[i] = '\0';
            if (i > 0) {
                v32term_puts(line);
                v32term_putc('\n');
                v32term_flush();
                execute_line(line);
            }
            i = 0;
        } else if (i < DOS_LINE_MAX - 1) {
            line[i] = c;
            i++;
        }
    }
    dos_fclose(h);
}

static void dos_banner(void)
{
    printf("\nV32DOS Version %s\n", DOS_VERSION);
    printf("A DOS for the Vircon32 fantasy console\n");
    run_config();                    /* CONFIG.SYS: drivers, default device */
    printf("Boot device: %s\n\n", dfs_devname(dos_boot_dev));
    fdisk_status(DOS_DEV_MEM);
    fdisk_status(DOS_DEV_RAM);
    fdisk_status(DOS_DEV_CART);
    fdisk_status(DOS_DEV_BIOS);
    printf("\n");
    if (kbd_connected())
        printf("Keyboard: v32kbd device on gamepad port %d\n", kbd_port);
    else
        printf("No v32io keyboard: the gamepad on-screen keyboard will be used\n");
    printf("\n");
    if (dfs_locked[DOS_DEV_MEM]) {
        printf("MEM: is %s-addressed: put DEVICE=%s in\n",
               dfs_drv[DOS_DEV_MEM]->unit, dfs_drv[DOS_DEV_MEM]->name);
        printf("CONFIG.SYS, or type %s ON, to use it.\n\n",
               dfs_drv[DOS_DEV_MEM]->command);
    }
    run_autoexec();
}

void main(void)
{
    char line[DOS_LINE_MAX];

    v32_exit_prompt = "Press START to restart V32DOS.";
    v32term_key_source = v32dos_getkey;
    v32term_init();
    kbd_reset(DOS_KBD_PORT);
    drv_register_all();              /* the drivers built into the cartridge */
    dfs_init();                      /* RAM:, CART:, MEM:, boot device */

    dos_banner();

    for (;;) {
        dos_print_prompt();
        v32term_flush();
        dos_getline(line);
        v32term_putc('\n');
        v32term_flush();
        if (line[0] == '\0')
            continue;
        execute_line(line);
        v32term_flush();
    }
}
