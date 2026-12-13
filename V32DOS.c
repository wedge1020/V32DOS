/* ****************************************************************************
 *  V32DOS.c -- V32DOS: a DOS for the Vircon32 fantasy console.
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
 *        BIOS: (B:)           V32BIOS's ROM volume, read-only (absent without it)
 *      All writable devices have DOS-style directories (CD MD RD). The
 *      session starts on the boot device: MEM: when a formatted card is
 *      ready, else CART:. An AUTOEXEC.BAT in the boot device's root is
 *      run at boot, so the cartridge can explain itself the first time
 *      and the card can take over once the user has copied the starter
 *      files across.
 *
 *  Boot: CONFIG.SYS in the boot device's root is read first (src/config.c);
 *  its DEVICE=BYTEADDR.SYS line loads the byte addressing driver (mod/byteaddr.c):
 *  MEM: and RAM: volumes prepared from then on store four bytes to a word.
 *
 *  The prompt is COMMAND.COM (src/shell.c). Every command but CD, PATH
 *  and EXIT is a file in C:\DOS (src/cmdtab.c) found along PATH.
 *
 *  Commands: CLS DIR CD MD RD TYPE EDIT BASIC COPY MOVE DEL REN FREE MEM FORMAT
 *            FDISK BYTEADDR SPACESAVE RAMDISK DATE TIME ECHO KBD VER HELP SET PATH
 *            SETUP SYS ZM ASM EXIT (the up arrow recalls command history; a
 *            device name typed alone switches devices; BASIC runs a .BAS
 *            program). All of them are files in C:\DOS, and all but CD, PATH,
 *            SET and EXIT are programs (mod/*.c) or drivers.
 *
 *  Build: one translation unit, in C, with v32cc (the files below are
 *  #included by their path from this directory), then v32as, then packrom:
 *
 *      v32cc --null 0 -I . -I <v32cxx>/libc --rom-xml obj/V32DOS.xml -o obj/V32DOS.asm V32DOS.c
 *      v32as -o obj/V32DOS.vbin obj/V32DOS.asm        (make / Make.sh do all of it)
 *
 *  (--hosted: v32cc's own libc supplies the terminal, printf,
 *  malloc, the time functions and the on-screen keyboard; no source of it is
 *  compiled into the cartridge any more). V32DOS takes 0 as the null pointer: --null 0.
 *  The cart-packing XML is written by v32cc; tools/mkrom.sh converts the
 *  sound and runs packrom.
 *
 *  Keyboard needs the v32io USB adapter or a modified emulator with the
 *  v32kbd device; see the v32io project.
 * ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <v32term.h>
#include <video.h>
#include <input.h>
#include <memcard.h>
#include <audio.h>
#ifdef V32DOS_HEAPCHECK                  /* make HEAPCHECK=1: the TLSF heap (--malloc=tlsf) with its checks on, for auditing */
#include <v32tlsf.h>
#endif

/* the one sound in the cart: a square wave that PLAY/SOUND/BEEP of BASIC.COM pitch (mod/snd.h;
 * os->tone_sound tells the program where it is) */
#sound SND_TONE "assets/tone.wav"
#ifdef __V32CC__
/* v32c++ turned the name of a #sound into its id; v32cc leaves it alone: the id is the position in the list */
#define SND_TONE 0
#endif
/* the hard drive sounds (tools/mkhdd.py, src/hdd.c): power on, an access, one head step */
#sound SND_HDD "assets/hdd.wav"
#ifdef __V32CC__
#define SND_HDD 1
#endif

/* ---- configuration ------------------------------------------------------ */

/* the constants and structures shared with loadable modules: devices, the
 * directory layout, the driver and the API table (mod/dosapi.h) */
#include "mod/dosapi.h"

#define DOS_VERSION        "20261213-dev"
#define DOS_KBD_PORT       2       /* default v32kbd gamepad port (0-3) */
#define DOS_KBD_QUEUE      64      /* queued key events */
#define DOS_HISTORY        16      /* remembered commands */
#define DOS_MAX_OPEN       8       /* files open at once (a batch file, a redirection, the command's own) */
#define CFG_MAX            1536    /* longest CONFIG.SYS, in characters */
#define DOS_RAMDISK_WORDS  131072  /* RAM disk size, in words */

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
#define v32term_putc(c) dos_out_putc(c)     /* from here on, output can be redirected (io.c) */
#define v32term_puts(s) dos_out_puts(s)
#ifdef V32DOS_ROMHOST
#include "mod/modnone.h" /* the kernel inside V32BIOS: no modules of its own, B:\DOS has them */
#include "mod/gamenone.h" /* ...and no story files: B:\GAMES has them (bios/romvol-extra) */
#include "mod/ccnone.h"  /* ...and no C compiler: it does not fit the BIOS ROM (docs/CC.md); C: has it */
#else
#include "mod/ccfiles.h" /* CC.COM and C:\INC, baked in by `make cc` (mod/buildcc.sh) */
#include "mod/gamefiles.h" /* story files baked in by `make games` (tools/getzork.sh); empty as shipped */
#ifdef V32DOS_OPTMODS
#include "obj/modO/modfiles.h" /* make opt: the optimized modules (mod/build.sh with MODOPT) */
#else
#include "mod/modfiles.h" /* the modules baked into the cartridge as files */
#endif
#endif
#include "src/driver.c"  /* the driver table: storage drivers register here */
#include "src/cmdtab.c"  /* C:\DOS\*.COM: one file for each command */
#include "src/hdd.c"     /* the hard drive sounds */
#include "src/fs.c"      /* the devices, directories, files */
#include "src/bootrd.c"   /* the placeholder BYTEADDR.SYS: reads byte-addressed volumes */
#include "src/config.c"  /* CONFIG.SYS: read at boot, loads the drivers */
#include "src/cmds.c"    /* the commands */
#include "src/shell.c"   /* COMMAND.COM: finds and runs the command files */
#include "src/loader.c"  /* loads modules (drivers, programs) from files */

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

/* AUTOEXEC.BAT in the root of the boot device is run at boot by the
 * shell (src/shell.c), its lines echoed and executed as if typed. */
static void run_autoexec(void)
{
    char path[DOS_MAX_PATH + 16];

    scopy(path, dfs_devname(dos_boot_dev));
    sappend(path, "\\AUTOEXEC.BAT");
    if (sh_exists(path))
        run_batch(path, "", "");
}

static void dos_banner(void)
{
    int d;

    printf("\nV32DOS Version %s\n", DOS_VERSION);
    printf("A DOS for the Vircon32 fantasy console\n");
    run_config();                    /* CONFIG.SYS: drivers, shell, default device */
    hdd_power_on();                  /* (sound is off until CONFIG.SYS has said whether it is wanted) */
    printf("Boot device: %s\n\n", dfs_devname(dos_boot_dev));
    fdisk_show_all();
    printf("\n");
    if (kbd_connected())
        printf("Keyboard: v32kbd device on gamepad port %d\n", kbd_port);
    else
        printf("No v32io keyboard: the gamepad on-screen keyboard will be used\n");
    sh_load_shell();                 /* COMMAND.COM */
    printf("\n");
    for (d = 0; d < DOS_DEVICES; d++)
        if (dfs_is_card(d) && dfs_locked[d]) {
            printf("%s is %s-addressed: put DEVICE=%s in\n", dfs_devname(d),
                   dfs_drv[d]->unit, dfs_drv[d]->name);
            printf("CONFIG.SYS, or type %s ON, to use it.\n\n",
                   dfs_drv[d]->command);
            break;
        }
    run_autoexec();
}

#ifdef V32DOS_HEAPCHECK
/* make HEAPCHECK=1 (docs/BUILD.md): every bad free (twice, not a block, outside the heap) and every write into a freed block
 * is reported on the screen (the write into a freed block only with HEAPCHECK=2), so a session that hits one no longer matches its golden screens */
static void heap_error(v32_tlsf *h, void *p, const char *what)
{
    (void)h;
    printf("\n*** heap: %s (%d) ***\n", what, (int)p);
}

/* what tests/leak.sh reads after a run with v32sim's --dump (repeatable since v32sim 20261213): the payload words in use after
 * each command (a ring of the last 64), how many commands, and every bad free or check problem so far */
int heapcheck_log[64];
int heapcheck_n;
int heapcheck_bad;

static void heap_audit(void)
{
    struct v32_tlsf_stats st;
    int n = v32_tlsf_check(v32_tlsf_default());
    if (n)
        printf("\n*** heap: %d problem(s) found by the check ***\n", n);
    v32_tlsf_stats(v32_tlsf_default(), &st);
    heapcheck_log[heapcheck_n & 63] = (int)st.used;
    heapcheck_n++;
    heapcheck_bad = n + v32_tlsf_default()->errors;
}
#endif

void main(void)
{
    char line[DOS_LINE_MAX];

    /* V32BIOS leaves the address of its ROM volume in the last word of RAM, which
     * the stack (it starts there and counts down first) never writes: read it
     * before anything else */
    bios_rom = *(int *)DOS_BIOS_MAILBOX;
    boot_hint_disk = (bios_rom & 0x80000000) != 0;     /* bit 31: the BIOS booted DISK:, which holds no boot image */
    /* bit 30: the BIOS setup turned the drive sounds off (only believed in a word that is a BIOS address) */
    hdd_wanted = 1;
    if ((bios_rom & 0x3FF00000) == 0x10000000 && (bios_rom & 0x40000000) != 0)
        hdd_wanted = 0;
    bios_rom &= 0x3FFFFFFF;

    v32_exit_prompt = "Press START to restart V32DOS.";
    v32term_key_source = V32DOS_getkey;
    v32term_init();
    v32_stdio_terminal();            /* printf/getchar on the terminal... */
    v32_set_stdout(dos_out_putc);    /* ...but the output can be redirected */
#ifdef V32DOS_HEAPCHECK
#if V32DOS_HEAPCHECK > 1                 /* HEAPCHECK=2: also poison freed blocks (each free refills what it merges with, up to the
                                           whole free heap: far too slow for tests/run.sh's waits, for a session by hand) */
    v32_tlsf_set_flags(v32_tlsf_default(), V32_TLSF_CHECK);
#endif
    v32_tlsf_set_error(v32_tlsf_default(), heap_error);
#endif
    kbd_reset(DOS_KBD_PORT);
    drv_register_all();              /* the drivers built into the cartridge */
    sh_register();                   /* the built-in commands, PATH */
    mod_api_init();                  /* the table loaded modules call through */
    dfs_init();                      /* RAM:, CART:, MEM:, boot device */

    dos_banner();

    for (;;) {
        dos_driver_poll_all();
        dos_print_prompt();
        v32term_flush();
        dos_getline(line);
        v32term_putc('\n');
        v32term_flush();
        if (line[0] == '\0')
            continue;
        sh_typed(line);
#ifdef V32DOS_HEAPCHECK
        heap_audit();
#endif
        v32term_flush();
    }
}
