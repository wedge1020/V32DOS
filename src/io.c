/* ****************************************************************************
 *  V32DOS-io.c -- V32DOS keyboard input (V32DOS 1.1).
 *
 *  The v32io keyboard (a v32kbd device): a USB keyboard the console sees
 *  as an ordinary gamepad. Its 11 controls are data bits, packed by
 *  kbd_scan() exactly as the v32io C library does (bit n = INP port
 *  0x402 + n):
 *
 *    bits 0-1  strobe: Left on the 1st event, Right on the 2nd, ...
 *              a NEW event is a side different from the last one seen
 *    bit  2    Up:     the key was pressed
 *    bit  3    Down:   the key was released
 *    bits 4-10 the 7-bit key code (Start = bit 0 of the code ... R = bit 6)
 *
 *  At most one event per frame, held until the next one, so the device
 *  is read on EVERY frame (kbd_update() polls once per frame, guarded by
 *  the frame counter; every key reader loops v32term_frame + kbd_update).
 *
 *  Key codes: the unshifted US-layout character for keys that have one
 *  ('a'-'z', '0'-'9', space and ` - = [ ] \ ; ' , . /), and for the rest:
 *  1 up, 2 down, 3 left, 4 right, 5 caps lock, 6/7 left/right shift,
 *  8 backspace, 9 tab, 10/11 left/right ctrl, 12 left alt, 13 enter,
 *  14-25 F1-F12, 26 right alt, 27 escape, 28/29 left/right gui,
 *  127 delete.
 *
 *  With no v32kbd device in the port, dos_raw_key() falls back to the
 *  gamepad on-screen keyboard (v32osk_getkey), so the shell works with
 *  a plain controller too.
 *
 *  This file is #included by V32DOS.c: it needs the configuration
 *  defines (DOS_KBD_PORT, DOS_KBD_QUEUE) and v32cc's libc (<v32term.h>: terminal, OSK).
 * ****************************************************************************/

static int kbd_port = DOS_KBD_PORT;
static int kbd_down_at[128];        /* the frame each key went down at, 0 while it is up, -1 down but stale (src/game.c: the
                                       keyboard as a pad; kbd_down_stale) */
static int kbd_strobe = 0;          /* last strobe side seen (0/1/2) */
static int kbd_polled = -1;         /* frame of the last poll (-1: none) */
static int kbd_shift = 0;           /* shift keys currently held */
static int kbd_caps = 0;            /* caps lock state */
static int kbd_ctrl = 0;            /* ctrl keys currently held */
/* Auto-repeat: a USB keyboard repeats nothing by itself (the host does that), and the v32io device reports
 * only presses and releases, so the repeat is made here: a typable or editing key held for DOS_KBD_DELAY
 * frames is typed again every DOS_KBD_RATE frames until its release is seen. */
#ifndef DOS_KBD_DELAY
#define DOS_KBD_DELAY 24            /* frames (60/s) before the first repeat */
#endif
#ifndef DOS_KBD_RATE
#define DOS_KBD_RATE 3              /* frames between repeats */
#endif
#ifndef DOS_KBD_GAP
#define DOS_KBD_GAP 2               /* frames without a poll after which a held key is forgotten (its release may have been missed) */
#endif
static int dos_break = 0;           /* Ctrl-C was pressed (os->breakhit takes it) */
static int kbd_held = 0;            /* the key code being held (0: none) */
static int kbd_held_at = 0;         /* frame of its press, then of its last repeat */
static int kbd_repeating = 0;       /* its first repeat has been made */
static int kbd_queue[DOS_KBD_QUEUE];
static int kbd_qhead = 0;
static int kbd_qcount = 0;

static char *unshifted_keys = "`1234567890-=[]\\;',./";
static char *shifted_keys   = "~!@#$%^&*()_+{}|:\"<>?";

static int kbd_frame_counter(void)
{
    asm { "in R0, TIM_FrameCounter" }
}

/* Every control of the keyboard's gamepad as one packed word.
 * The program's selected gamepad (0) is selected again afterwards. */
static int kbd_scan(void)
{
    int word = 0;

    select_gamepad(kbd_port);
    if (gamepad_left() > 0)         word |= 1;      /* bit 0: strobe side 1 */
    if (gamepad_right() > 0)        word |= 2;      /* bit 1: strobe side 2 */
    if (gamepad_up() > 0)           word |= 4;      /* bit 2: pressed */
    if (gamepad_down() > 0)         word |= 8;      /* bit 3: released */
    if (gamepad_button_start() > 0) word |= 16;     /* bit 4: code bit 0 */
    if (gamepad_button_a() > 0)     word |= 32;
    if (gamepad_button_b() > 0)     word |= 64;
    if (gamepad_button_x() > 0)     word |= 128;
    if (gamepad_button_y() > 0)     word |= 256;
    if (gamepad_button_l() > 0)     word |= 512;
    if (gamepad_button_r() > 0)     word |= 1024;   /* bit 10: code bit 6 */
    select_gamepad(0);
    return word;
}

/* Is any gamepad (a v32kbd device looks like one) plugged into the port? */
static int kbd_connected(void)
{
    int r;

    select_gamepad(kbd_port);
    r = gamepad_is_connected();
    select_gamepad(0);
    return r;
}

/* Point the keyboard at another gamepad port, starting over: the side the
 * device shows now becomes the baseline, so its last event from before is
 * not taken as new. */
static void kbd_reset(int port)
{
    kbd_port = port;
    kbd_qhead = 0;
    kbd_qcount = 0;
    kbd_shift = 0;
    kbd_caps = 0;
    kbd_ctrl = 0;
    kbd_polled = -1;
    kbd_held = 0;
    kbd_strobe = kbd_scan() & 3;
}

static dos_hook dos_pump = 0;   /* a running program's hook (os->set_pump): BASIC keeps its music going */

/* Read the device, once per frame at most: decode a new event if any. */
static void kbd_update(void)
{
    int frame, word, side, code, pressed;

    if (dos_pump != 0)
        dos_pump();
    frame = kbd_frame_counter();
    if (frame == kbd_polled)
        return;
    /* The device shows ONE event per frame and we see only the frames we poll. While a command runs (DIR, a
     * program that reads no keys) nothing polls, and a key RELEASE that comes meanwhile is lost: the held key
     * would then repeat for good. So after a gap in polling, whatever was held is forgotten; a key really still
     * down is repeated again from its next press. */
    if (kbd_polled >= 0 && frame - kbd_polled > DOS_KBD_GAP) {
        kbd_held = 0;
        for (code = 0; code < 128; code++)  /* releases may have been missed too */
            kbd_down_at[code] = 0;
    }
    kbd_polled = frame;

    if (kbd_held != 0 && kbd_qcount == 0 && (kbd_scan() & 3) == kbd_strobe &&   /* (no event waiting: it may be the release) */
        frame - kbd_held_at >= (kbd_repeating ? DOS_KBD_RATE : DOS_KBD_DELAY)) {
        kbd_held_at = frame;        /* one more press of the held key */
        kbd_repeating = 1;
        kbd_queue[kbd_qhead] = kbd_held + 256;
        kbd_qcount = 1;
    }

    word = kbd_scan();
    side = word & 3;
    if (side == 0)
        return;                     /* no event since power on */
    if (side == kbd_strobe)
        return;                     /* same side: no new event */
    kbd_strobe = side;

    code = (word >> 4) & 127;
    if (code == 0)
        return;                     /* code 0 is never sent */
    pressed = (word & 4) != 0;
    if (pressed) {
        if (kbd_down_at[code] == 0)
            kbd_down_at[code] = frame;
    } else
        kbd_down_at[code] = 0;

    /* modifiers are state, not events */
    if (code == 5) {                /* caps lock */
        if (pressed)
            kbd_caps = !kbd_caps;
        return;
    }
    if (code == 6 || code == 7) {   /* shift */
        if (pressed)
            kbd_shift++;
        else if (kbd_shift > 0)
            kbd_shift--;
        return;
    }
    if (code == 10 || code == 11) { /* ctrl */
        if (pressed)
            kbd_ctrl++;
        else if (kbd_ctrl > 0)
            kbd_ctrl--;
        return;
    }
    if (code == 12 || code == 26 || code == 28 || code == 29)
        return;                     /* alt and gui keys are tracked nowhere */
    if (pressed && kbd_ctrl > 0 && code == 'c') {
        dos_break = 1;              /* Ctrl-C: not a key to type, and not one to repeat */
        return;
    }

    if (pressed) {
        kbd_held = code;
        kbd_held_at = frame;
        kbd_repeating = 0;
    } else if (code == kbd_held)
        kbd_held = 0;
    if (kbd_qcount < DOS_KBD_QUEUE) {
        int ev;

        ev = code;
        if (pressed)
            ev += 256;
        kbd_queue[(kbd_qhead + kbd_qcount) % DOS_KBD_QUEUE] = ev;
        kbd_qcount++;
    }
    /* a full queue drops new events, as the v32lua runtime does */
}

/* for how many frames key `code` has been down: 0 up (or stale), 1 the frame of its press */
static int kbd_down_frames(int code)
{
    if (code <= 0 || code > 127 || kbd_down_at[code] <= 0)
        return 0;
    return kbd_frame_counter() - kbd_down_at[code] + 1;
}

/* the keys down now count as up until they are released and pressed again: the Enter that started a program is not a
 * START for it (src/loader.c, before a program runs) */
static void kbd_down_stale(void)
{
    int i;

    for (i = 0; i < 128; i++)
        if (kbd_down_at[i] != 0)
            kbd_down_at[i] = -1;
}

static int kbd_pop(void)
{
    int ev;

    if (kbd_qcount == 0)
        return 0;
    ev = kbd_queue[kbd_qhead];
    kbd_qhead = (kbd_qhead + 1) % DOS_KBD_QUEUE;
    kbd_qcount--;
    return ev;
}

/* The character a pressed key types, shift and caps lock applied
 * (US layout, as the v32io keyboards report). -1: not a typable key. */
static int kbd_char(int code)
{
    int i;

    if (code < 32 || code > 126)
        return -1;
    if (code >= 'a' && code <= 'z') {
        if ((kbd_shift > 0) != (kbd_caps > 0))
            return code - 32;
        return code;
    }
    if (kbd_shift > 0) {
        for (i = 0; unshifted_keys[i] != '\0'; i++)
            if (unshifted_keys[i] == code)
                return shifted_keys[i];
    }
    return code;
}

/* The next key press, as a code: arrows are 1 up, 2 down, 3 left,
 * 4 right; 8 backspace, 9 tab, 13 enter, 14-25 F1-F12, 27 escape,
 * 127 delete; typable keys are the character they type. Waits for the
 * next frame between polls so the device is read every frame. With no
 * device in the port, falls back to the gamepad on-screen keyboard
 * (which returns characters, plus ESC/backspace/enter from its B, X
 * and START buttons). */
static int kbd_next_key(void)
{
    int ev, code, c;

    while (kbd_qcount > 0) {
        ev = kbd_pop();
        code = ev & 255;
        if (!(ev & 256))
            continue;                       /* releases are not typed */
        if (code >= 32 && code <= 126) {
            c = kbd_char(code);
            if (c >= 32)
                return c;
            continue;
        }
        return code;                         /* a special key, as a code */
    }
    return -1;
}

/* ---- redirection: where the standard output goes and where the standard input comes from -----
 * The shell (shell.c) points these at open files for `cmd > file`, `cmd < file` and `a | b`. V32DOS.c
 * then renames v32term_putc and v32term_puts to the functions below, so every printed character of
 * the shell, the built-in commands, printf and the modules goes through one place. */
static int dos_out_h = -1;              /* an open file the output is written to, -1: the screen */
static int dos_in_h = -1;               /* an open file the keys are read from, -1: the keyboard */
static int dos_in_eof = 0;              /* the redirected input has just ended */
static int dos_fputc(int h, int c);
static int dos_fgetc(int h);

/* Read the keyboard device if this frame has not been read yet. Output goes through here (below), so a
 * command that prints for a long time still reads the keyboard every frame: no key (or key release, or
 * Ctrl-C) is lost while it runs, and what was typed ahead waits in the queue. */
static void dos_pollkeys(void)
{
    if (kbd_frame_counter() != kbd_polled)
        kbd_update();
}

static void dos_out_putc(int c)
{
    if (dos_out_h == -2)
        return;                         /* > NUL */
    if (dos_out_h >= 0) {
        dos_fputc(dos_out_h, c);
        return;
    }
    dos_pollkeys();
    v32term_putc(c);
}

static void dos_out_puts(const char *s)
{
    while (*s != '\0') {
        dos_out_putc(*s);
        s++;
    }
}

static int dos_key_break = 0;           /* the last 3 from dos_raw_key was Ctrl-C, not the left arrow */

static int dos_raw_key(void)
{
    int c;

    if (dos_in_h >= 0) {                    /* `< file`: the file's characters, then a line end, then the keyboard */
        c = dos_fgetc(dos_in_h);
        if (c >= 0)
            return c & 255;
        dos_in_h = -1;
        dos_in_eof = 1;
        return 10;
    }
    if (!kbd_connected())
        return v32osk_getkey();
    for (;;) {
        v32term_frame();
        kbd_update();
        if (dos_break) {                    /* Ctrl-C at a prompt or an INPUT: ETX, which a line reader takes like ESC */
            dos_break = 0;
            dos_key_break = 1;              /* ...and says so: the left arrow is a 3 too (the prompt's editor tells them apart) */
            return 3;
        }
        c = kbd_next_key();
        if (c >= 0)
            return c;
    }
}

/* The next key press if there is one, else -1; never waits and never
 * draws. (Without a keyboard device there is no way to ask the on-screen
 * keyboard without opening it, so this is always -1 then.) */
static int dos_poll_key(void)
{
    if (!kbd_connected())
        return -1;
    kbd_update();
    return kbd_next_key();
}

/* The v32term key source: characters for getchar()/fgets(), with the
 * navigation and function keys filtered out. */
int V32DOS_getkey(void)
{
    int c;

    for (;;) {
        c = dos_raw_key();
        if (c >= 1 && c <= 4)
            continue;                       /* arrows */
        if (c >= 14 && c <= 25)
            continue;                       /* F1-F12 */
        return c;
    }
}

/* Read a line with the v32kbd keys: backspace edits, ESC clears, Enter ends it
 * (echoed as a newline). Used by programs (os->getline) and FDISK. */
static int dos_read_line(char *buf, int max)
{
    int i = 0, c;
    int echo = dos_in_h < 0;                /* keys from a file are not echoed */

    if (max < 1)
        return 0;
    buf[0] = '\0';
    if (dos_in_eof)
        return -1;                          /* the redirected input has ended (the shell clears this) */
    for (;;) {
        c = dos_raw_key();
        if (dos_in_eof && i == 0)
            return -1;                      /* the redirected input has no more lines */
        if (c == 13 || c == 10)
            break;
        if (c == 8 || c == 127) {
            if (i > 0) {
                i--;
                buf[i] = '\0';
                if (echo)
                    v32term_puts("\b \b");
            }
            continue;
        }
        if (c == 27 || c == 3) {
            while (i > 0) {
                i--;
                if (echo)
                    v32term_puts("\b \b");
            }
            buf[0] = '\0';
            continue;
        }
        if (c == 9)
            c = ' ';
        if (c >= 32 && c < 127 && i < max - 1) {
            buf[i] = c;
            i++;
            buf[i] = '\0';
            if (echo)
                v32term_putc(c);
        }
    }
    if (echo)
        v32term_putc('\n');
    return i;
}
