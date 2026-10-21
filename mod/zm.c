/* ****************************************************************************
 *  zm.c -- ZM.COM, a loadable PROGRAM: a Z-machine interpreter (version 3).
 *
 *  Plays Infocom-format story files (.Z3): Zork, Planetfall, Hitchhiker's...
 *  and anything compiled for version 3 (ZILF, Inform with -v3).
 *
 *      ZM ZORK1.Z3            play a story (a path or a device may be given)
 *
 *  It is the reference example of a module with a RUNTIME of its own: it
 *  reads a data file through the file API, owns the keyboard and the 80x24
 *  screen through the version 5 API, saves and restores games as files, and
 *  frees everything when it ends. Nothing here is specific to Zork.
 *
 *  Layout: row 0 is the status line (reverse video); rows 1-23 are the story's
 *  text, written with the teletype (puts / putc), which scrolls the whole
 *  screen, so the status line is repainted before every input and every
 *  [MORE]. Text is word-wrapped here, at 79 columns.
 *
 *  Memory: the story is held ONE BYTE PER WORD (a 90 KB story is 90 K words
 *  of the console's 4 M), so a byte read is one word read.
 *
 *  Not here (not in version 3): sound, windows, timed input, undo.
 *
 *  Build:  v32mod -p -o ZM.COM mod/zm.c              (mod/build.sh does)
 * ****************************************************************************/

#include "dosmod.h"

#define STK_MAX      2048       /* call frames and the evaluation stack, in words */
#define MEM_MAX      131072     /* a version 3 story is at most 128 KB */
#define LINEW        79         /* characters in a line of text */
#define PAGE_LINES   21         /* lines of output between inputs before [MORE] */
#define S3_MAX       8          /* nested output stream 3 redirections */

static int *m;                  /* the story, one byte per word */
static int *orig;               /* the dynamic memory as the file had it */
static int dynlen;              /* size of dynamic memory (the static base) */
static int flen;                /* file length in bytes, from the header */
static int hdr_globals, hdr_objs, hdr_dict, hdr_abbr, hdr_init;
static int stk[STK_MAX];
static int sp, fp, pc;
static int running;
static int rnd_seed;
static int rnd_fixed;
static char story_name[DOS_MAX_PATH + 4];

/* ---- output ------------------------------------------------------------------- */

static int zdecode(int addr, int unused);

static int ccol, crow, lines;   /* the teletype cursor, as far as we know it */
static int wn;                  /* characters waiting in the current word */
static int wbuf[LINEW + 2];
static int cap_on, capn;        /* capturing text (the status line's room name) */
static char capbuf[84];
static int s3_depth;
static int s3_addr[S3_MAX];
static int s3_count[S3_MAX];

static int rb(int a)
{
    return m[a & 0x1FFFF];
}

static int rw(int a)
{
    return (m[a & 0x1FFFF] << 8) | m[(a + 1) & 0x1FFFF];
}

static void wb(int a, int v)
{
    a &= 0x1FFFF;
    if (a < dynlen)
        m[a] = v & 255;
}

static void ww(int a, int v)
{
    wb(a, (v >> 8) & 255);
    wb(a + 1, v & 255);
}

static void die(char *msg)
{
    os->puts("\n[ZM: ");
    os->puts(msg);
    os->puts(" at ");
    os->putd(pc);
    os->puts("]\n");
    running = 0;
}

static int s16(int x)
{
    x &= 0xFFFF;
    if (x & 0x8000)
        return x - 65536;
    return x;
}

/* an unsigned number as text */
static void numtext(char *out, int n)
{
    char tmp[16];
    int i = 0, j = 0, neg = 0;

    if (n < 0) {
        neg = 1;
        n = -n;
    }
    if (n == 0)
        tmp[i++] = '0';
    while (n > 0) {
        tmp[i++] = '0' + (n % 10);
        n = n / 10;
    }
    if (neg)
        out[j++] = '-';
    while (i > 0)
        out[j++] = tmp[--i];
    out[j] = '\0';
}

/* the status line, from the story's own state */
static void paint_status(void)
{
    int obj, i, col;
    char right[40], num[16];
    char name[84];

    os->term_fill(0, 0, 1, DOS_COLS, ' ' | DOS_ATTR_REVERSE);
    obj = rw(hdr_globals);               /* global 0: the current room */
    name[0] = '\0';
    if (obj > 0) {
        int t = rw(hdr_objs + 62 + (obj - 1) * 9 + 7);
        capn = 0;
        cap_on = 1;
        zdecode(t + 1, 0);
        cap_on = 0;
        for (i = 0; i < capn && i < 50; i++)
            name[i] = capbuf[i];
        name[i] = '\0';
    }
    os->term_text(0, 1, name, DOS_ATTR_REVERSE);
    if (rb(1) & 2) {                     /* a clock: hours and minutes */
        int h = s16(rw(hdr_globals + 2)), mi = s16(rw(hdr_globals + 4));
        right[0] = '\0';
        scopy(right, "Time: ");
        numtext(num, (h % 12 == 0) ? 12 : h % 12);
        sappend(right, num);
        sappend(right, ":");
        if (mi < 10)
            sappend(right, "0");
        numtext(num, mi);
        sappend(right, num);
        sappend(right, (h >= 12) ? " PM" : " AM");
    } else {
        scopy(right, "Score: ");
        numtext(num, s16(rw(hdr_globals + 2)));
        sappend(right, num);
        sappend(right, "  Moves: ");
        numtext(num, s16(rw(hdr_globals + 4)));
        sappend(right, num);
    }
    col = DOS_COLS - 1 - slen(right);
    if (col < 0)
        col = 0;
    os->term_text(0, col, right, DOS_ATTR_REVERSE);
    os->term_goto(crow, ccol);
}

static void more_prompt(void)
{
    paint_status();
    os->term_text(crow, 0, "[MORE]", DOS_ATTR_REVERSE);
    os->getkey();
    os->term_fill(crow, 0, 1, 6, ' ');
    os->term_goto(crow, 0);
    lines = 0;
}

static void newline(void)
{
    os->putc('\n');
    ccol = 0;
    if (crow < DOS_ROWS - 1)
        crow++;
    lines++;
    if (lines >= PAGE_LINES)
        more_prompt();
}

static void flush_word(void)
{
    int i;

    if (wn == 0)
        return;
    if (ccol + wn > LINEW)
        newline();
    for (i = 0; i < wn; i++)
        os->putc(wbuf[i]);
    ccol += wn;
    wn = 0;
}

/* one character of the story's output, ZSCII */
static void out_char(int c)
{
    if (c == 13 || c == 10) {
        flush_word();
        newline();
    } else if (c == 32) {
        flush_word();
        if (ccol < LINEW) {
            os->putc(' ');
            ccol++;
        }
    } else if (c > 32 && c < 127) {
        if (wn >= LINEW)
            flush_word();
        wbuf[wn++] = c;
    }
}

static void zemit(int c)
{
    if (s3_depth > 0) {
        wb(s3_addr[s3_depth - 1] + 2 + s3_count[s3_depth - 1], c);
        s3_count[s3_depth - 1]++;
        return;
    }
    if (cap_on) {
        if (capn < 80 && c >= 32 && c < 127)
            capbuf[capn++] = c;
        return;
    }
    out_char(c);
}

static void zputs(char *s)
{
    while (*s) {
        out_char(*s);
        s++;
    }
}

/* ---- text: Z-characters ---------------------------------------------------------- */

static char *a0chars = "abcdefghijklmnopqrstuvwxyz";
static char *a1chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static char *a2chars = "  0123456789.,!?_#'\"/\\-:()";
static int abbrev_depth;

/* Print the string at `addr`; returns the address after it. */
static int zdecode(int addr, int unused)
{
    int w, c, i, alpha, shift = -1, pend = 0, esc = 0, eh = 0, last = 0, idx, wa;

    alpha = 0;
    while (!last && running) {
        w = rw(addr);
        addr += 2;
        last = w & 0x8000;
        for (i = 2; i >= 0; i--) {
            c = (w >> (i * 5)) & 31;
            if (pend) {
                idx = 32 * (pend - 1) + c;
                wa = rw(hdr_abbr + 2 * idx) * 2;
                pend = 0;
                if (abbrev_depth == 0) {
                    abbrev_depth++;
                    zdecode(wa, 0);
                    abbrev_depth--;
                }
            } else if (esc == 1) {
                eh = c;
                esc = 2;
            } else if (esc == 2) {
                zemit((eh << 5) | c);
                esc = 0;
            } else if (c == 0) {
                zemit(' ');
            } else if (c <= 3) {
                pend = c;
            } else if (c == 4) {
                shift = 1;
            } else if (c == 5) {
                shift = 2;
            } else {
                alpha = (shift >= 0) ? shift : 0;
                shift = -1;
                if (alpha == 2 && c == 6)
                    esc = 1;
                else if (alpha == 2 && c == 7)
                    zemit(13);
                else if (alpha == 0)
                    zemit(a0chars[c - 6]);
                else if (alpha == 1)
                    zemit(a1chars[c - 6]);
                else
                    zemit(a2chars[c - 6]);
            }
        }
    }
    return addr;
}

/* ---- the object tree and properties -------------------------------------------- */

static int oaddr(int o)
{
    return hdr_objs + 62 + (o - 1) * 9;
}

static int o_parent(int o)  { return m[oaddr(o) + 4]; }
static int o_sibling(int o) { return m[oaddr(o) + 5]; }
static int o_child(int o)   { return m[oaddr(o) + 6]; }
static void set_parent(int o, int v)  { wb(oaddr(o) + 4, v); }
static void set_sibling(int o, int v) { wb(oaddr(o) + 5, v); }
static void set_child(int o, int v)   { wb(oaddr(o) + 6, v); }

static int objcheck(int o)
{
    if (o < 1 || o > 255) {
        die("bad object");
        return 0;
    }
    return 1;
}

static void remove_obj(int o)
{
    int p, c;

    p = o_parent(o);
    if (p == 0)
        return;
    if (o_child(p) == o) {
        set_child(p, o_sibling(o));
    } else {
        c = o_child(p);
        while (c != 0 && o_sibling(c) != o)
            c = o_sibling(c);
        if (c != 0)
            set_sibling(c, o_sibling(o));
    }
    set_parent(o, 0);
    set_sibling(o, 0);
}

static void insert_obj(int o, int d)
{
    remove_obj(o);
    set_sibling(o, o_child(d));
    set_child(d, o);
    set_parent(o, d);
}

/* the address of the size byte of property `p` of object `o`, or 0 */
static int find_prop(int o, int p)
{
    int t, a, sz;

    t = rw(oaddr(o) + 7);
    a = t + 1 + 2 * rb(t);
    for (;;) {
        sz = rb(a);
        if (sz == 0)
            return 0;
        if ((sz & 31) == p)
            return a;
        if ((sz & 31) < p)
            return 0;
        a += 2 + (sz >> 5);
    }
}

static int attr_test(int o, int at)
{
    return (m[oaddr(o) + (at >> 3)] & (0x80 >> (at & 7))) != 0;
}

static void attr_set(int o, int at, int on)
{
    int a = oaddr(o) + (at >> 3), bit = 0x80 >> (at & 7);

    if (on)
        wb(a, m[a] | bit);
    else
        wb(a, m[a] & ~bit);
}

/* ---- variables, calls, branches ------------------------------------------------ */

static int getv(int v)
{
    if (v == 0) {
        if (sp <= 0) {
            die("stack underflow");
            return 0;
        }
        return stk[--sp];
    }
    if (v < 16)
        return stk[fp + v - 1];
    return rw(hdr_globals + 2 * (v - 16));
}

static void setv(int v, int val)
{
    val &= 0xFFFF;
    if (v == 0) {
        if (sp >= STK_MAX - 2) {
            die("stack overflow");
            return;
        }
        stk[sp++] = val;
    } else if (v < 16) {
        stk[fp + v - 1] = val;
    } else {
        ww(hdr_globals + 2 * (v - 16), val);
    }
}

/* variable `v` named by an operand: the stack is read and written in place */
static int get_ind(int v)
{
    if (v == 0)
        return (sp > 0) ? stk[sp - 1] : 0;
    return getv(v);
}

static void set_ind(int v, int val)
{
    val &= 0xFFFF;
    if (v == 0) {
        if (sp > 0)
            stk[sp - 1] = val;
        else
            stk[sp++] = val;
    } else {
        setv(v, val);
    }
}

static void do_ret(int val)
{
    int sv;

    if (fp < 3) {
        die("return from the main routine");
        return;
    }
    sp = fp;
    sv = stk[--sp];
    fp = stk[--sp];
    pc = stk[--sp];
    setv(sv, val);
}

static void do_call(int packed, int nargs, int *args, int storevar)
{
    int addr, nl, i;

    packed &= 0xFFFF;
    if (packed == 0) {
        setv(storevar, 0);
        return;
    }
    addr = packed * 2;
    nl = rb(addr);
    addr++;
    if (nl > 15 || sp + nl + 4 >= STK_MAX) {
        die("bad call");
        return;
    }
    stk[sp++] = pc;
    stk[sp++] = fp;
    stk[sp++] = storevar;
    fp = sp;
    for (i = 0; i < nl; i++) {
        if (i < nargs)
            stk[sp++] = args[i] & 0xFFFF;
        else
            stk[sp++] = rw(addr + 2 * i);
    }
    pc = addr + 2 * nl;
}

static void branch(int cond)
{
    int b, off, sense;

    b = rb(pc);
    pc++;
    sense = b & 0x80;
    if (b & 0x40) {
        off = b & 0x3F;
    } else {
        off = ((b & 0x3F) << 8) | rb(pc);
        pc++;
        if (off & 0x2000)
            off -= 0x4000;
    }
    if ((cond != 0) == (sense != 0)) {
        if (off == 0)
            do_ret(0);
        else if (off == 1)
            do_ret(1);
        else
            pc += off - 2;
    }
}

/* ---- the dictionary and the parser ------------------------------------------------ */

static int is_sep(int ch)
{
    int n = rb(hdr_dict), i;

    for (i = 0; i < n; i++)
        if (rb(hdr_dict + 1 + i) == ch)
            return 1;
    return 0;
}

/* look up the `len` characters at `at`; the entry's address, or 0 */
static int dict_lookup(int at, int len)
{
    int zc[12], n = 0, i, ch, p, k, w0, w1, nsep, elen, count, base, lo, hi, mid, e, c0, c1;

    for (i = 0; i < len && n < 6; i++) {
        ch = m[at + i];
        if (ch >= 'a' && ch <= 'z') {
            zc[n++] = ch - 'a' + 6;
            continue;
        }
        p = -1;
        for (k = 2; k < 26; k++)
            if (a2chars[k] == ch)
                p = k;
        if (p >= 0) {
            zc[n++] = 5;
            zc[n++] = 6 + p;
        } else {
            zc[n++] = 5;
            zc[n++] = 6;
            zc[n++] = (ch >> 5) & 31;
            zc[n++] = ch & 31;
        }
    }
    while (n < 6)
        zc[n++] = 5;
    w0 = (zc[0] << 10) | (zc[1] << 5) | zc[2];
    w1 = (zc[3] << 10) | (zc[4] << 5) | zc[5] | 0x8000;
    nsep = rb(hdr_dict);
    elen = rb(hdr_dict + 1 + nsep);
    count = s16(rw(hdr_dict + 2 + nsep));
    base = hdr_dict + 4 + nsep;
    if (count >= 0) {                     /* sorted: binary search */
        lo = 0;
        hi = count - 1;
        while (lo <= hi) {
            mid = (lo + hi) / 2;
            e = base + mid * elen;
            c0 = rw(e);
            c1 = rw(e + 2);
            if (c0 == w0 && c1 == w1)
                return e;
            if (c0 < w0 || (c0 == w0 && c1 < w1))
                lo = mid + 1;
            else
                hi = mid - 1;
        }
        return 0;
    }
    count = -count;                       /* unsorted: look at every entry */
    for (i = 0; i < count; i++) {
        e = base + i * elen;
        if (rw(e) == w0 && rw(e + 2) == w1)
            return e;
    }
    return 0;
}

static void tokenize(int text, int parse)
{
    int len = 0, i = 0, nw = 0, maxw, start, wl, p, ch;

    while (m[text + 1 + len] != 0 && len < 255)
        len++;
    maxw = rb(parse);
    while (i < len && nw < maxw) {
        while (i < len && m[text + 1 + i] == ' ')
            i++;
        if (i >= len)
            break;
        start = i;
        if (is_sep(m[text + 1 + i])) {
            i++;
        } else {
            while (i < len) {
                ch = m[text + 1 + i];
                if (ch == ' ' || is_sep(ch))
                    break;
                i++;
            }
        }
        wl = i - start;
        p = parse + 2 + nw * 4;
        ww(p, dict_lookup(text + 1 + start, wl));
        wb(p + 2, wl);
        wb(p + 3, start + 1);
        nw++;
    }
    wb(parse + 1, nw);
}

static void do_sread(int text, int parse)
{
    char buf[100];
    int max, n, i, c;

    flush_word();
    paint_status();
    max = rb(text);
    if (max > 78)
        max = 78;
    os->term_goto(crow, ccol);
    n = os->getline(buf, max + 1);
    ccol = 0;
    if (crow < DOS_ROWS - 1)
        crow++;
    lines = 0;
    for (i = 0; i < n; i++) {
        c = buf[i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        wb(text + 1 + i, c);
    }
    wb(text + 1 + n, 0);
    tokenize(text, parse);
}

/* ---- arithmetic ---------------------------------------------------------------------- */

static int zdiv(int a, int b)
{
    int neg = 0, q;

    if (b == 0) {
        die("division by zero");
        return 0;
    }
    if (a < 0) {
        a = -a;
        neg = !neg;
    }
    if (b < 0) {
        b = -b;
        neg = !neg;
    }
    q = a / b;
    return neg ? -q : q;
}

static int zmod(int a, int b)
{
    int neg = 0, r;

    if (b == 0) {
        die("division by zero");
        return 0;
    }
    if (a < 0) {
        a = -a;
        neg = 1;
    }
    if (b < 0)
        b = -b;
    r = a % b;
    return neg ? -r : r;
}

static int zrandom(int range)
{
    if (range < 0) {
        rnd_seed = -range;
        rnd_fixed = 1;
        return 0;
    }
    if (range == 0) {
        rnd_seed = os->ticks();
        rnd_fixed = 0;
        return 0;
    }
    rnd_seed = (rnd_seed * 1103515245 + 12345) & 0x7FFFFFFF;
    return 1 + ((rnd_seed >> 8) % range);
}

/* ---- the story file ----------------------------------------------------------------- */

static int load_story(char *name)
{
    int h, c, n = 0;

    h = os->fopen(name, 0);
    if (h < 0) {
        os->print_error();
        return 0;
    }
    m = (int *)os->malloc(MEM_MAX + 16);
    if (m == 0) {
        os->fclose(h);
        os->puts("Not enough memory for the story.\n");
        return 0;
    }
    while (n < MEM_MAX && (c = os->fgetc(h)) >= 0)
        m[n++] = c & 255;
    os->fclose(h);
    if (n < 64) {
        os->puts("That is not a story file.\n");
        return 0;
    }
    if (m[0] != 3) {
        os->puts("ZM plays version 3 stories only (this one is version ");
        os->putd(m[0]);
        os->puts(").\n");
        return 0;
    }
    dynlen = (m[0x0E] << 8) | m[0x0F];
    flen = ((m[0x1A] << 8) | m[0x1B]) * 2;
    if (flen == 0 || flen > n)
        flen = n;
    if (dynlen < 64 || dynlen > n) {
        os->puts("Bad story header.\n");
        return 0;
    }
    orig = (int *)os->malloc(dynlen + 1);
    if (orig == 0) {
        os->puts("Not enough memory for the story.\n");
        return 0;
    }
    {
        int i;
        for (i = 0; i < dynlen; i++)
            orig[i] = m[i];
    }
    hdr_init = (m[6] << 8) | m[7];
    hdr_dict = (m[8] << 8) | m[9];
    hdr_objs = (m[10] << 8) | m[11];
    hdr_globals = (m[12] << 8) | m[13];
    hdr_abbr = (m[0x18] << 8) | m[0x19];
    return 1;
}

static void start_state(void)
{
    sp = 0;
    fp = 0;
    pc = hdr_init;
    s3_depth = 0;
    /* flags 1: the status line is available; no windows, no variable pitch */
    m[1] &= ~(0x10 | 0x20 | 0x40);
}

static void do_restart(void)
{
    int i;

    for (i = 0; i < dynlen; i++)
        m[i] = orig[i];
    start_state();
}

static int verify_checksum(void)
{
    int i, sum = 0;

    for (i = 0x40; i < flen; i++)
        sum += (i < dynlen) ? orig[i] : m[i];
    return (sum & 0xFFFF) == rw(0x1C);
}

/* ---- save and restore ------------------------------------------------------------------ */

static void default_save_name(char *out)
{
    int i, last = -1, dot = -1, j = 0;

    for (i = 0; story_name[i] != '\0'; i++) {
        if (story_name[i] == '\\' || story_name[i] == '/' || story_name[i] == ':') {
            last = i;
            dot = -1;
        } else if (story_name[i] == '.') {
            dot = i;
        }
    }
    i = last + 1;
    while (story_name[i] != '\0' && i != dot && j < 8) {
        out[j++] = story_name[i];
        i++;
    }
    out[j] = '\0';
    sappend(out, ".SAV");
}

static void ask_file(char *prompt, char *name)
{
    char def[16];
    int n;

    default_save_name(def);
    flush_word();
    zputs(prompt);
    zputs(def);
    zputs("]: ");
    flush_word();
    os->term_goto(crow, ccol);
    n = os->getline(name, DOS_MAX_PATH);
    ccol = 0;
    if (crow < DOS_ROWS - 1)
        crow++;
    if (n == 0)
        scopy(name, def);
}

static void put3(int h, int v)
{
    os->fputc(h, v & 255);
    os->fputc(h, (v >> 8) & 255);
    os->fputc(h, (v >> 16) & 255);
}

static int get3(int h)
{
    int a = os->fgetc(h), b = os->fgetc(h), c = os->fgetc(h);

    if (a < 0 || b < 0 || c < 0)
        return -1;
    return a | (b << 8) | (c << 16);
}

/* 1 on success. `pcsave` is where execution resumes (at the branch). */
static int do_save(void)
{
    char name[DOS_MAX_PATH + 4];
    int h, i, run, d;

    ask_file("Save to file [", name);
    h = os->fopen(name, 1);
    if (h < 0) {
        os->print_error();
        return 0;
    }
    os->fputc(h, 'Z');
    os->fputc(h, 'M');
    os->fputc(h, 'S');
    os->fputc(h, '1');
    os->fputc(h, rb(2));
    os->fputc(h, rb(3));
    for (i = 0; i < 6; i++)
        os->fputc(h, rb(0x12 + i));
    put3(h, pc);
    put3(h, sp);
    put3(h, fp);
    for (i = 0; i < sp; i++)
        put3(h, stk[i]);
    run = 0;
    for (i = 0; i < dynlen; i++) {
        d = m[i] ^ orig[i];
        if (d == 0) {
            run++;
            if (run == 255) {
                os->fputc(h, 0);
                os->fputc(h, 255);
                run = 0;
            }
        } else {
            if (run > 0) {
                os->fputc(h, 0);
                os->fputc(h, run);
                run = 0;
            }
            os->fputc(h, d);
        }
    }
    if (run > 0) {
        os->fputc(h, 0);
        os->fputc(h, run);
    }
    os->fclose(h);
    return 1;
}

static int do_restore(void)
{
    char name[DOS_MAX_PATH + 4];
    int h, i, pos, b, n, ok = 1, npc, nsp, nfp, v;

    ask_file("Restore from file [", name);
    h = os->fopen(name, 0);
    if (h < 0) {
        os->print_error();
        return 0;
    }
    if (os->fgetc(h) != 'Z' || os->fgetc(h) != 'M' || os->fgetc(h) != 'S' || os->fgetc(h) != '1') {
        os->fclose(h);
        zputs("Not a ZM save file.\n");
        return 0;
    }
    if (os->fgetc(h) != rb(2) || os->fgetc(h) != rb(3)) {
        os->fclose(h);
        zputs("That save belongs to a different story.\n");
        return 0;
    }
    for (i = 0; i < 6; i++)
        if (os->fgetc(h) != rb(0x12 + i))
            ok = 0;
    if (!ok) {
        os->fclose(h);
        zputs("That save belongs to a different story.\n");
        return 0;
    }
    npc = get3(h);
    nsp = get3(h);
    nfp = get3(h);
    if (npc < 0 || nsp < 0 || nsp > STK_MAX || nfp < 0 || nfp > nsp) {
        os->fclose(h);
        zputs("Damaged save file.\n");
        return 0;
    }
    for (i = 0; i < nsp; i++) {
        v = get3(h);
        if (v < 0) {
            os->fclose(h);
            zputs("Damaged save file.\n");
            return 0;
        }
        stk[i] = v;
    }
    pos = 0;
    while (pos < dynlen) {
        b = os->fgetc(h);
        if (b < 0) {
            os->fclose(h);
            zputs("Damaged save file.\n");
            return 0;
        }
        if (b == 0) {
            n = os->fgetc(h);
            if (n < 0)
                n = 0;
            while (n > 0 && pos < dynlen) {
                m[pos] = orig[pos];
                pos++;
                n--;
            }
        } else {
            m[pos] = orig[pos] ^ b;
            pos++;
        }
    }
    os->fclose(h);
    m[1] &= ~(0x10 | 0x20 | 0x40);
    pc = npc;
    sp = nsp;
    fp = nfp;
    return 1;
}

/* ---- the interpreter ---------------------------------------------------------------------- */

static void print_number(int n)
{
    char t[16];
    int i;

    numtext(t, n);
    for (i = 0; t[i] != '\0'; i++)
        zemit(t[i]);
}

static void step(void)
{
    int b, cls, num, key, nops, i, ty, st, a, r, t;
    int v[4];

    b = rb(pc);
    pc++;
    nops = 0;
    if (b >= 0xC0) {                        /* variable form */
        cls = (b & 0x20) ? 3 : 2;
        num = b & 31;
        ty = rb(pc);
        pc++;
        for (i = 0; i < 4; i++) {
            t = (ty >> (6 - 2 * i)) & 3;
            if (t == 3)
                break;
            if (t == 0) {
                v[nops++] = rw(pc);
                pc += 2;
            } else if (t == 1) {
                v[nops++] = rb(pc);
                pc++;
            } else {
                v[nops++] = getv(rb(pc));
                pc++;
            }
        }
    } else if (b >= 0x80) {                 /* short form */
        num = b & 15;
        t = (b >> 4) & 3;
        if (t == 3) {
            cls = 0;
        } else {
            cls = 1;
            if (t == 0) {
                v[0] = rw(pc);
                pc += 2;
            } else if (t == 1) {
                v[0] = rb(pc);
                pc++;
            } else {
                v[0] = getv(rb(pc));
                pc++;
            }
            nops = 1;
        }
    } else {                                /* long form: two operands */
        cls = 2;
        num = b & 31;
        if (b & 0x40)
            v[0] = getv(rb(pc));
        else
            v[0] = rb(pc);
        pc++;
        if (b & 0x20)
            v[1] = getv(rb(pc));
        else
            v[1] = rb(pc);
        pc++;
        nops = 2;
    }
    if (!running)
        return;
    for (i = nops; i < 4; i++)
        v[i] = 0;
    key = (cls << 5) + num;                 /* 0OP 0.., 1OP 32.., 2OP 64.., VAR 96.. */

    switch (key) {
    /* ---- 0OP ---- */
    case 0:  do_ret(1); break;                                  /* rtrue */
    case 1:  do_ret(0); break;                                  /* rfalse */
    case 2:  pc = zdecode(pc, 0); break;                        /* print */
    case 3:  pc = zdecode(pc, 0); zemit(13); do_ret(1); break;  /* print_ret */
    case 4:  break;                                             /* nop */
    case 5:                                                     /* save */
        flush_word();
        branch(do_save());
        break;
    case 6:                                                     /* restore */
        flush_word();
        if (do_restore())
            branch(1);
        else
            branch(0);
        break;
    case 7:  do_restart(); break;                               /* restart */
    case 8:  do_ret(getv(0)); break;                            /* ret_popped */
    case 9:  getv(0); break;                                    /* pop */
    case 10: running = 0; break;                                /* quit */
    case 11: zemit(13); break;                                  /* new_line */
    case 12: paint_status(); break;                             /* show_status */
    case 13: branch(verify_checksum()); break;                  /* verify */

    /* ---- 1OP ---- */
    case 32: branch(s16(v[0]) == 0); break;                     /* jz */
    case 33:                                                    /* get_sibling */
        if (!objcheck(v[0])) break;
        r = o_sibling(v[0]);
        setv(rb(pc++), r);
        branch(r != 0);
        break;
    case 34:                                                    /* get_child */
        if (!objcheck(v[0])) break;
        r = o_child(v[0]);
        setv(rb(pc++), r);
        branch(r != 0);
        break;
    case 35:                                                    /* get_parent */
        if (!objcheck(v[0])) break;
        setv(rb(pc++), o_parent(v[0]));
        break;
    case 36:                                                    /* get_prop_len */
        st = rb(pc++);
        a = v[0] & 0xFFFF;
        setv(st, (a == 0) ? 0 : (rb(a - 1) >> 5) + 1);
        break;
    case 37:                                                    /* inc */
        set_ind(v[0], s16(get_ind(v[0])) + 1);
        break;
    case 38:                                                    /* dec */
        set_ind(v[0], s16(get_ind(v[0])) - 1);
        break;
    case 39:  zdecode(v[0] & 0xFFFF, 0); break;                 /* print_addr */
    case 41:                                                    /* remove_obj */
        if (objcheck(v[0]))
            remove_obj(v[0]);
        break;
    case 42:                                                    /* print_obj */
        if (!objcheck(v[0])) break;
        zdecode(rw(oaddr(v[0]) + 7) + 1, 0);
        break;
    case 43:  do_ret(v[0]); break;                              /* ret */
    case 44:  pc += s16(v[0]) - 2; break;                       /* jump */
    case 45:  zdecode((v[0] & 0xFFFF) * 2, 0); break;           /* print_paddr */
    case 46:  setv(rb(pc++), get_ind(v[0])); break;             /* load */
    case 47:  setv(rb(pc++), ~v[0]); break;                     /* not */

    /* ---- 2OP ---- */
    case 65:                                                    /* je */
        a = v[0] & 0xFFFF;
        r = (a == (v[1] & 0xFFFF));
        if (nops > 2 && a == (v[2] & 0xFFFF)) r = 1;
        if (nops > 3 && a == (v[3] & 0xFFFF)) r = 1;
        branch(r);
        break;
    case 66:  branch(s16(v[0]) < s16(v[1])); break;             /* jl */
    case 67:  branch(s16(v[0]) > s16(v[1])); break;             /* jg */
    case 68:                                                    /* dec_chk */
        r = s16(get_ind(v[0])) - 1;
        set_ind(v[0], r);
        branch(r < s16(v[1]));
        break;
    case 69:                                                    /* inc_chk */
        r = s16(get_ind(v[0])) + 1;
        set_ind(v[0], r);
        branch(r > s16(v[1]));
        break;
    case 70:                                                    /* jin */
        if (!objcheck(v[0])) break;
        branch(o_parent(v[0]) == (v[1] & 0xFFFF));
        break;
    case 71:  branch((v[0] & v[1]) == v[1]); break;             /* test */
    case 72:  setv(rb(pc++), v[0] | v[1]); break;               /* or */
    case 73:  setv(rb(pc++), v[0] & v[1]); break;               /* and */
    case 74:                                                    /* test_attr */
        if (!objcheck(v[0])) break;
        branch(attr_test(v[0], v[1]));
        break;
    case 75:                                                    /* set_attr */
        if (objcheck(v[0]))
            attr_set(v[0], v[1], 1);
        break;
    case 76:                                                    /* clear_attr */
        if (objcheck(v[0]))
            attr_set(v[0], v[1], 0);
        break;
    case 77:  set_ind(v[0], v[1]); break;                       /* store */
    case 78:                                                    /* insert_obj */
        if (objcheck(v[0]) && objcheck(v[1]))
            insert_obj(v[0], v[1]);
        break;
    case 79:                                                    /* loadw */
        setv(rb(pc++), rw(v[0] + 2 * v[1]));
        break;
    case 80:                                                    /* loadb */
        setv(rb(pc++), rb(v[0] + v[1]));
        break;
    case 81:                                                    /* get_prop */
        st = rb(pc++);
        if (!objcheck(v[0])) break;
        a = find_prop(v[0], v[1]);
        if (a == 0)
            r = rw(hdr_objs + 2 * (v[1] - 1));
        else if ((rb(a) >> 5) == 0)
            r = rb(a + 1);
        else
            r = rw(a + 1);
        setv(st, r);
        break;
    case 82:                                                    /* get_prop_addr */
        st = rb(pc++);
        if (!objcheck(v[0])) break;
        a = find_prop(v[0], v[1]);
        setv(st, (a == 0) ? 0 : a + 1);
        break;
    case 83:                                                    /* get_next_prop */
        st = rb(pc++);
        if (!objcheck(v[0])) break;
        if (v[1] == 0) {
            t = rw(oaddr(v[0]) + 7);
            a = t + 1 + 2 * rb(t);
        } else {
            a = find_prop(v[0], v[1]);
            if (a == 0) {
                die("get_next_prop of a missing property");
                break;
            }
            a += 2 + (rb(a) >> 5);
        }
        setv(st, rb(a) & 31);
        break;
    case 84:  setv(rb(pc++), s16(v[0]) + s16(v[1])); break;     /* add */
    case 85:  setv(rb(pc++), s16(v[0]) - s16(v[1])); break;     /* sub */
    case 86:  setv(rb(pc++), s16(v[0]) * s16(v[1])); break;     /* mul */
    case 87:                                                    /* div */
        st = rb(pc++);
        setv(st, zdiv(s16(v[0]), s16(v[1])));
        break;
    case 88:                                                    /* mod */
        st = rb(pc++);
        setv(st, zmod(s16(v[0]), s16(v[1])));
        break;

    /* ---- VAR ---- */
    case 96:                                                    /* call */
        st = rb(pc++);
        do_call(v[0], nops - 1, v + 1, st);
        break;
    case 97:  ww(v[0] + 2 * v[1], v[2]); break;                 /* storew */
    case 98:  wb(v[0] + v[1], v[2]); break;                     /* storeb */
    case 99:                                                    /* put_prop */
        if (!objcheck(v[0])) break;
        a = find_prop(v[0], v[1]);
        if (a == 0) {
            die("put_prop of a missing property");
            break;
        }
        if ((rb(a) >> 5) == 0)
            wb(a + 1, v[2]);
        else
            ww(a + 1, v[2]);
        break;
    case 100: do_sread(v[0] & 0xFFFF, v[1] & 0xFFFF); break;    /* sread */
    case 101: zemit(v[0] & 255); break;                         /* print_char */
    case 102: print_number(s16(v[0])); break;                   /* print_num */
    case 103:                                                   /* random */
        st = rb(pc++);
        setv(st, zrandom(s16(v[0])));
        break;
    case 104:                                                   /* push */
        if (sp >= STK_MAX - 2) {
            die("stack overflow");
            break;
        }
        stk[sp++] = v[0] & 0xFFFF;
        break;
    case 105:                                                   /* pull */
        r = getv(0);
        set_ind(v[0], r);
        break;
    case 106: break;                                            /* split_window */
    case 107: break;                                            /* set_window */
    case 115:                                                   /* output_stream */
        a = s16(v[0]);
        if (a == 3) {
            if (s3_depth < S3_MAX) {
                s3_addr[s3_depth] = v[1] & 0xFFFF;
                s3_count[s3_depth] = 0;
                s3_depth++;
            }
        } else if (a == -3 && s3_depth > 0) {
            s3_depth--;
            ww(s3_addr[s3_depth], s3_count[s3_depth]);
        }
        break;
    case 116: break;                                            /* input_stream */
    case 117: break;                                            /* sound_effect */
    default:
        die("unknown opcode");
        break;
    }
}

void main(void)
{
    char *p = os->args;
    int i = 0;

    while (*p == ' ')
        p++;
    while (*p != '\0' && *p != ' ' && i < DOS_MAX_PATH)
        story_name[i++] = *p++;
    story_name[i] = '\0';
    if (i == 0) {
        os->puts("Usage: ZM story.z3\n");
        os->puts("Plays a version 3 Z-machine story (Zork, and others).\n");
        return;
    }
    m = 0;
    orig = 0;
    if (load_story(story_name)) {
        os->cls();
        crow = 1;
        ccol = 0;
        lines = 0;
        wn = 0;
        cap_on = 0;
        abbrev_depth = 0;
        rnd_seed = os->ticks() | 1;
        rnd_fixed = 0;
        running = 1;
        start_state();
        os->term_attr(0);
        os->term_goto(1, 0);
        paint_status();
        while (running)
            step();
        flush_word();
        os->term_goto(crow, ccol);
        os->puts("\n[ZM: the story has ended]\n");
    }
    if (m != 0)
        os->free(m);
    if (orig != 0)
        os->free(orig);
}
