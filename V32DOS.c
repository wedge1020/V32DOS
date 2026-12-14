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
#define DOS_HISTORY        32      /* remembered commands (16 until 20261213) */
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

static int dos_term_attr = 0;           /* the attribute printing uses (os->term_attr, CLS): the prompt's editor restores it */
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

/* ---- command line reading: an editor with history and completion ---------------------
 *
 * The line is drawn from a known screen cell (le_y, le_x: where its first character is), so the cursor can move
 * anywhere in it, across the 80-column wrap, and an edit in the middle redraws only from there. v32term keeps its
 * cursor to itself, so the origin is found with a probe: a blank printed with an attribute bit nothing else uses, then
 * looked for on the screen. Scrolling while the line is drawn is worked out from where it must have reached.
 *
 *   Left / Right, Ctrl-B / Ctrl-F   move          Up / Down, Ctrl-P / Ctrl-N   the history
 *   Ctrl-A / Ctrl-E                 start / end   Backspace, Delete            delete before / under the cursor
 *   Tab (Ctrl-I)                    complete the word; a second Tab that cannot add anything lists the choices
 *   ESC, Ctrl-C                     clear the line   F3                        the previous command, as Up
 * The Ctrl- keys are for the on-screen keyboard (R then the letter), which has no arrows; with a v32kbd keyboard the
 * arrows are the keys (its codes 1-4 are the arrows, so Ctrl-A..D cannot be told from them). */

static char history[DOS_HISTORY][DOS_LINE_MAX];
static int hist_count = 0;
static char hist_draft[DOS_LINE_MAX];

#define LE_PROBE 0x10000                /* a cell bit v32term does not use */

static int le_y, le_x;                  /* the screen cell of the line's first character */
static char *le_buf;
static int le_len, le_pos;

static void dos_print_prompt(void);

static void le_origin(void)
{
    int y, x;

    v32term_attr(LE_PROBE | dos_term_attr);
    v32term_putc(' ');
    v32term_attr(dos_term_attr);
    for (y = V32TERM_ROWS - 1; y >= 0; y--)
        for (x = V32TERM_COLS - 1; x >= 0; x--)
            if (v32term_get(y, x) & LE_PROBE) {
                v32term_set(y, x, ' ' | dos_term_attr);
                le_y = y;
                le_x = x;
                v32term_goto(y, x);
                return;
            }
    le_y = V32TERM_ROWS - 1;            /* not reached: the probe is always on the screen */
    le_x = 0;
}

/* put the cursor before character k */
static void le_goto(int k)
{
    int t = le_x + k;
    int y = le_y + t / V32TERM_COLS;
    int x = t % V32TERM_COLS;

    if (x == 0 && k > 0) {              /* just past a full row: where the wrap is pending, so nothing scrolls yet */
        y--;
        x = V32TERM_COLS;
    }
    v32term_goto(y, x);
}

/* draw characters from..le_len-1, then `blanks` blanks over what was there, and leave the cursor at le_pos */
static void le_draw(int from, int blanks)
{
    int i, last, row;

    le_goto(from);
    for (i = from; i < le_len; i++)
        v32term_putc(le_buf[i]);
    for (i = 0; i < blanks; i++)
        v32term_putc(' ');
    last = le_len + blanks - 1;         /* the last cell written */
    if (last >= from) {
        row = le_y + (le_x + last) / V32TERM_COLS;
        if (row > V32TERM_ROWS - 1)
            le_y -= row - (V32TERM_ROWS - 1);   /* the screen scrolled under the line */
    }
    le_goto(le_pos);
}

/* replace the whole line with `text` (history, ESC) */
static void le_set(char *text)
{
    int old = le_len;

    scopy(le_buf, text);
    le_len = slen(le_buf);
    le_pos = le_len;
    le_draw(0, old > le_len ? old - le_len : 0);
}

static int le_insert(char *text)
{
    int n = slen(text), i;

    if (le_len + n > DOS_LINE_MAX - 1)
        return 0;
    for (i = le_len; i >= le_pos; i--)
        le_buf[i + n] = le_buf[i];
    for (i = 0; i < n; i++)
        le_buf[le_pos + i] = text[i];
    le_len += n;
    le_pos += n;
    le_draw(le_pos - n, 0);
    return 1;
}

static void le_delete(int at)
{
    int i;

    for (i = at; i < le_len; i++)
        le_buf[i] = le_buf[i + 1];
    le_len--;
    le_pos = at;
    le_draw(at, 1);
}

/* Tab: complete the word before the cursor (src/shell.c sh_complete). `again`: the last key was a Tab too, so when this
 * one cannot add anything it lists the choices and draws the prompt and the line again under them. */
static int le_complete(int again)
{
    char word[DOS_LINE_MAX];
    char add[DOS_LINE_MAX];
    int ws = le_pos, i, j, n, k, common, first;

    while (ws > 0 && le_buf[ws - 1] != ' ' && le_buf[ws - 1] != '|' && le_buf[ws - 1] != '<' && le_buf[ws - 1] != '>')
        ws--;
    for (i = ws; i < le_pos; i++)
        word[i - ws] = upch(le_buf[i]);
    word[le_pos - ws] = '\0';
    k = le_pos - ws;
    i = ws;
    while (i > 0 && le_buf[i - 1] == ' ')
        i--;
    first = i == 0 || le_buf[i - 1] == '|';
    n = sh_complete(word, first);
    if (n == 0)
        return 0;
    common = slen(sh_comp[0]);
    for (i = 1; i < n; i++) {
        for (j = 0; j < common && sh_comp[i][j] == sh_comp[0][j]; j++)
            ;
        common = j;
    }
    if (common > k || n == 1) {
        for (i = k; i < common; i++)
            add[i - k] = sh_comp[0][i];
        add[common - k] = '\0';
        if (n == 1 && sh_comp[0][common - 1] != '\\')
            sappend(add, " ");
        for (i = ws; i < ws + k; i++)   /* what was typed becomes the name's own case */
            le_buf[i] = sh_comp[0][i - ws];
        le_draw(ws, 0);
        le_insert(add);
        return 1;
    }
    if (!again)
        return 0;
    le_pos = le_len;                    /* the choices, under the line, then the line again */
    le_goto(le_len);
    v32term_putc('\n');
    for (i = 0; i < n; i++) {
        j = 0;
        while (sh_comp[i][j] != '\0')
            v32term_putc(sh_comp[i][j++]);
        if (i % 5 == 4 || i == n - 1)
            v32term_putc('\n');
        else
            for (; j < 16; j++)
                v32term_putc(' ');
    }
    dos_print_prompt();
    le_origin();
    le_draw(0, 0);
    return 1;
}

static void dos_getline(char *buf)
{
    int c, nav, osk, brk, tabs = 0, done;


    buf[0] = '\0';
    hist_draft[0] = '\0';
    nav = hist_count;
    le_buf = buf;
    le_len = 0;
    le_pos = 0;
    le_origin();

    for (;;) {
        v32term_flush();
        c = dos_raw_key();
        brk = dos_key_break;
        dos_key_break = 0;
        osk = !kbd_connected();
        if (osk) {                          /* the on-screen keyboard types control characters: Ctrl-P etc. */
            if (c == 16)
                c = 1;
            else if (c == 14)
                c = 2;
            else if (c == 2)
                c = 3;
            else if (c == 6)
                c = 4;
            else if (c == 1)
                c = 0x101;                  /* Ctrl-A: start */
            else if (c == 5)
                c = 0x105;                  /* Ctrl-E: end */
            else if (c == 3)
                brk = 1;
        } else if (c == 16) {
            c = 1;                          /* F3: the previous command */
        }
        if (c == 3 && brk)
            c = 27;                         /* Ctrl-C: clear the line, as ESC */
        if (c == 13 || c == 10)
            break;                          /* enter: done */
        done = 0;
        if (c == 9) {                       /* tab: complete */
            done = le_complete(tabs > 0);
            tabs++;
            continue;
        }
        tabs = 0;
        if (c == 8 || (c == 127 && le_pos == le_len)) {     /* backspace (and delete at the end) */
            if (le_pos > 0)
                le_delete(le_pos - 1);
        } else if (c == 127) {              /* delete: the character under the cursor */
            le_delete(le_pos);
        } else if (c == 27) {               /* escape: clear the line */
            le_set("");
        } else if (c == 3) {                /* left */
            if (le_pos > 0) {
                le_pos--;
                le_goto(le_pos);
            }
        } else if (c == 4) {                /* right */
            if (le_pos < le_len) {
                le_pos++;
                le_goto(le_pos);
            }
        } else if (c == 0x101) {
            le_pos = 0;
            le_goto(0);
        } else if (c == 0x105) {
            le_pos = le_len;
            le_goto(le_len);
        } else if (c == 1) {                /* up: previous command */
            if (nav > 0) {
                if (nav == hist_count)
                    scopy(hist_draft, buf);
                nav--;
                le_set(history[nav % DOS_HISTORY]);
            }
        } else if (c == 2) {                /* down: next command */
            if (nav < hist_count) {
                nav++;
                le_set(nav == hist_count ? hist_draft : history[nav % DOS_HISTORY]);
            }
        } else if (c >= 32 && c < 127) {
            char one[2];

            one[0] = c;
            one[1] = '\0';
            le_insert(one);
        }
    }
    le_pos = le_len;
    le_goto(le_len);
    buf[le_len] = '\0';
    if (le_len > 0) {
        if (hist_count == 0 ||
            !streq(history[(hist_count - 1) % DOS_HISTORY], buf)) {
            scopy(history[hist_count % DOS_HISTORY], buf);
            hist_count++;
        }
    }
}


#include "src/game.c"    /* the system calls for games: the screen, the pads, tones (DOSAPI 20) */

/* The prompt: the PROMPT variable's text (src/shell.c: PROMPT, SET PROMPT=), $P$G when it is not set. As in MS-DOS:
 * $P device and directory, $N device, $G >, $L <, $B |, $Q =, $S space, $$ $, $_ new line, $T time, $D date,
 * $V version, $A &, $C (, $F ), $H a backspace, $E nothing (there are no escape sequences). */
static void dos_print_prompt(void)
{
    char cwd[DOS_MAX_PATH + 12];
    char *p = sh_env_get("PROMPT");
    time_t t;
    struct tm *now;
    int c;

    if (p == 0)
        p = "$P$G";
    for (; *p != '\0'; p++) {
        if (*p != '$' || p[1] == '\0') {
            v32term_putc(*p);
            continue;
        }
        p++;
        c = upch(*p);
        if (c == 'P') {
            dos_show_cwd(cwd);
            v32term_puts(cwd);
        } else if (c == 'N') {
            v32term_puts(dfs_devname(dos_drive));
        } else if (c == 'G') {
            v32term_putc('>');
        } else if (c == 'L') {
            v32term_putc('<');
        } else if (c == 'B') {
            v32term_putc('|');
        } else if (c == 'Q') {
            v32term_putc('=');
        } else if (c == 'S') {
            v32term_putc(' ');
        } else if (c == '$') {
            v32term_putc('$');
        } else if (c == '_') {
            v32term_putc('\n');
        } else if (c == 'A') {
            v32term_putc('&');
        } else if (c == 'C') {
            v32term_putc('(');
        } else if (c == 'F') {
            v32term_putc(')');
        } else if (c == 'H') {
            v32term_putc('\b');
        } else if (c == 'V') {
            v32term_puts("V32DOS Version ");
            v32term_puts(DOS_VERSION);
        } else if (c == 'T' || c == 'D') {
            t = time(NULL);
            now = localtime(&t);
            if (c == 'T')
                sprintf(cwd, "%02d:%02d:%02d", now->tm_hour, now->tm_min, now->tm_sec);
            else
                sprintf(cwd, "%02d-%02d-%d", now->tm_mon + 1, now->tm_mday, now->tm_year + 1900);
            v32term_puts(cwd);
        }
    }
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
