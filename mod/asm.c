/* ****************************************************************************
 *  asm.c -- ASM.COM, a loadable PROGRAM: the Vircon32 assembler, on the console.
 *
 *      ASM [options] file.asm [more.asm ...]
 *
 *        -p        build a PROGRAM module, a .COM that V32DOS can run (the default)
 *        -d        build a DRIVER module (.SYS, loaded by DEVICE= or its command)
 *        -c        build a VBIN for a cartridge (code at 0x20000000)
 *        -b        build a VBIN for a BIOS      (code at 0x10000000)
 *        -o FILE   the output file (default: the first source's name with
 *                  .COM, .SYS or .VBN, in the current directory)
 *        -a N      the API version a module needs (default: this V32DOS's)
 *        -l        list the labels and their addresses
 *
 *  It is the assembler of the host tool v32as (flex and bison replaced by a
 *  hand-written scanner), built to run as a module: the same assembly language,
 *  the same encoding, byte for byte the same VBIN as the official assembler. It
 *  also reads what the C compiler writes (`%define NAME value` lines).
 *
 *  A MODULE is what makes it more than a toy. The assembler knows which words
 *  of the image are addresses (every use of a label), so it writes the module's
 *  relocation lists itself, and the loader can run the result at any address:
 *  no separate linker, no extra tool. The module convention is the loader's
 *  (docs/MODULES.md):
 *
 *      _main:  ...  ret          the entry point; required
 *      _os                       a label the assembler predefines: the address
 *                                of the word that holds the API table pointer
 *                                (mov R1, [_os])
 *      os_puts, os_getkey ...    the word offsets of the table's members
 *      DOS_ROWS, DOS_KEY_ESC ... the constants of dosapi.h
 *
 *  Calling the system from assembly: put the arguments at [SP], [SP+1]...
 *  (reserve them with isub SP, n), load the function pointer, `call` it; the
 *  result is in R0; registers other than SP and BP are not preserved.
 *  examples/HELLO.ASM is a complete example.
 *
 *  Differences from the host tool, which uses a listing, a stepper, a REPL and
 *  debug files: none of those. Float literals are rounded exactly (any number
 *  of digits up to 28 significant), except that results below the smallest
 *  normal float become zero.
 *
 *  It also reads what the C compiler writes for a module, so that a program can be
 *  compiled on the console (v32cc --pic-data, as tools/v32mod.c runs it) and
 *  assembled here into the same .COM, byte for byte, that v32mod makes on a PC:
 *
 *      .name           a file-local label: after the global label `_f:`, `.name`
 *                      is `_f__name` (as v32as has it)
 *      label+N label-N a label plus a constant, wherever a label is accepted
 *      datasym NAME    NAME is the base of the module's data (value 0): a word that
 *                      refers to NAME+N is a DATA relocation, like `_os`
 *      %ifdef NAME  %ifndef NAME  %else  %endif   (NAME: a %define)
 *
 *  A source that defines `_main` gets the start section from ASM (as above); one
 *  that does not must begin with its own, `call init / call main / hlt`, as the
 *  compiler writes it (when the compiler wrote only `call __function_main / hlt`,
 *  ASM adds the empty initializer `__v32mod_noinit` that v32mod adds). The data
 *  size of a module is `%define global___v32mod_end N` + 1 when the source has that
 *  sentinel (v32mod appends the global `__v32mod_end` to a C module), else the
 *  highest data word referred to + 1 (at least 1, for `_os`). See docs/ASM-NOTES.md.
 *
 *  Build:  v32mod -p -o ASM.COM mod/asm.c                (mod/build.sh does)
 * ****************************************************************************/

#include "dosmod.h"
#include "asmapi.h"

#define LNMAX      131072       /* one source line (a packed string can be 60 K) */
#define SBMAX      131072       /* the text of the strings on a line */
#define TOKMAX     80
#define MAXFIX     16384        /* forward references */
#define MAXSYM     16384
#define NAMEMAX    262144
#define HSIZE      32768        /* symbol hash table */
#define KWMAX      512
#define KWSIZE     2048
#define MOD_WORDS  MOD_MAX_WORDS  /* the loader's limit (dosapi.h); ASM takes less if memory is short */
#define MOD_MIN    65536        /* ...but not less than this */
#define START_WORDS 6           /* the start section ASM writes: call init, call main, hlt, init: ret */
#define LGMAX      256          /* the name of the last global label (for .local labels) */
#define CONDMAX    32           /* nesting of %ifdef */
#define VBIN_WORDS 262144

/* token types */
#define T_END      0
#define T_COMMA    1
#define T_LBRACK   2
#define T_RBRACK   3
#define T_PLUS     4
#define T_MINUS    5
#define T_NUMBER   6            /* tv: the 32 bits; tx: 1 for a float */
#define T_REG      7
#define T_SYSREG   8
#define T_PORT     9
#define T_LABEL    10           /* tv: the symbol */
#define T_LABELDEF 11
#define T_STRING   12           /* tv: start in sbuf; tx: length */
#define T_DIR      13           /* tv: 0 integer 1 float 2 string 3 zstring 4 pointer 5 datafile 6 datasym */
#define T_OP       14           /* tv: the opcode; tx: its class */
#define T_BAD      15

/* operand classes */
#define OC_NONE    0
#define OC_R       1
#define OC_RI      2
#define OC_RF      3
#define OC_RR      4
#define OC_JMP     5
#define OC_CJMP    6
#define OC_MOV     7
#define OC_LEA     8
#define OC_IN      9
#define OC_OUT     10

/* keyword kinds */
#define K_OP       0
#define K_DIR      1
#define K_REG      2
#define K_PORT     3
#define K_CONST    4
#define K_SYSREG   5

/* the kinds of immediate */
#define IM_NONE    0
#define IM_BITS    1
#define IM_SYM     2
#define IM_ADDR    3            /* an address worked out by the assembler (IP): relocated */

#define CODE_BASE  0x20000000
#define BIOS_BASE  0x10000000

/* ---- state ------------------------------------------------------------------------ */

static int   mode;              /* 'p' module program, 'd' driver, 'c' cart vbin, 'b' bios vbin */
static int   api_want;
static int   want_labels;
static int   base;              /* address of word 0 of the image */
static int   maxwords;
static int   errors, warnings;
static int   openfail;          /* a source file would not open */

static char *ln;                /* the current line */
static char *sbuf;              /* strings of the current line */
static int   sblen;
static int   lineno;
static char *curfile;

static int  *outw;              /* the image */
static int   nw;
static int  *crel;              /* relocations: indices of image words. One buffer, code ones from */
static int   ncr, ndr;          /* its bottom, data ones from its top down (DREL): a word is at most */
static int   relcap;            /* one of them, so they never meet */
#define DREL(i) crel[relcap - 1 - (i)]

/* .local labels: the last global label; a mangled name */
static char *lastglob;
static int   lastglob_n;
static char *lname;

/* %ifdef / %ifndef / %else / %endif */
static int   cskip[CONDMAX], cpar[CONDMAX], celse[CONDMAX];
static int   ncond;

static int   noinit_sym;        /* + 1: the start section had no initializer call; ASM adds one */

static int  *fixw, *fixs, *fixl; /* forward references: word, symbol, line */
static char **fixf;
static int   nfix;

/* symbols: labels (kind 0), data labels: _os and datasyms (1), constants from %define (2) */
static int  *sname, *saddr, *sdef, *skind, *sfloat, *snext;
static int   nsym;
static int  *shash;
static char *names;
static int   nnames;

/* keywords */
static char *kwname[KWMAX];
static int   kwkind[KWMAX], kwcls[KWMAX], kwval[KWMAX];
static int   kwtab[KWSIZE];
static int   nkw;

/* the tokens of the line */
static int   tt[TOKMAX], tv[TOKMAX], tx[TOKMAX];
static int   ntok, ti;
static int   lexerr;            /* the scanner has explained the problem already */

/* an immediate under construction */
static int   im_k, im_b, im_s;

static char *srcname[16];
static int   nsrc;
static char *outname;

/* ---- messages ----------------------------------------------------------------------- */

static void msg_where(char *kind)
{
    if (curfile != 0) {
        os->puts(curfile);
        os->putc('(');
        os->putd(lineno);
        os->puts("): ");
    }
    os->puts(kind);
    os->puts(": ");
}

static void err(char *text)
{
    msg_where("error");
    os->puts(text);
    os->putc('\n');
    errors++;
}

static void err_name(char *a, char *name, char *b)
{
    msg_where("error");
    os->puts(a);
    os->puts(name);
    os->puts(b);
    os->putc('\n');
    errors++;
}

static void warn(char *text)
{
    msg_where("warning");
    os->puts(text);
    os->putc('\n');
    warnings++;
}

static void fatal(char *text)
{
    os->puts("ASM: ");
    os->puts(text);
    os->putc('\n');
    errors++;
}

/* ---- characters --------------------------------------------------------------------- */

static int is_dig(int c)  { return c >= '0' && c <= '9'; }
static int is_xd(int c)   { return is_dig(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int is_alpha(int c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int is_idc(int c)  { return is_alpha(c) || is_dig(c) || c == '_'; }

static int up(int c)
{
    if (c >= 'a' && c <= 'z')
        return c - 32;
    return c;
}

/* ---- hashing: case-insensitive for keywords, exact for symbols ------------------------- */

static int hash_of(char *s, int n, int fold)
{
    int h = 5381, i, c;

    for (i = 0; i < n; i++) {
        c = s[i];
        if (fold)
            c = up(c);
        h = ((h * 33) + c) & 0xFFFFF;
    }
    return h;
}

/* ---- keywords --------------------------------------------------------------------------- */

static char *opnames = "HLT WAIT JMP CALL RET JT JF IEQ INE IGT IGE ILT ILE FEQ FNE FGT FGE FLT FLE MOV "
                       "LEA PUSH POP IN OUT MOVS SETS CMPS CIF CFI CIB CFB NOT AND OR XOR BNOT SHL IADD "
                       "ISUB IMUL IDIV IMOD ISGN IMIN IMAX IABS FADD FSUB FMUL FDIV FMOD FSGN FMIN FMAX "
                       "FABS FLR CEIL ROUND SIN ACOS ATAN2 LOG POW";
/* operand class of each opcode, one character each: 0 none 1 R 2 RI 3 RF 4 RR 5 JMP 6 CJMP 7 MOV 8 LEA 9 IN a OUT */
static char *opclasses = "005506622222233333378119a001111112221222222122133333133111111414";

static char *port_nm =
    "TIM_CurrentDate TIM_CurrentTime TIM_FrameCounter TIM_CycleCounter RNG_CurrentValue "
    "GPU_Command GPU_RemainingPixels GPU_ClearColor GPU_MultiplyColor GPU_ActiveBlending "
    "GPU_SelectedTexture GPU_SelectedRegion GPU_DrawingPointX GPU_DrawingPointY "
    "GPU_DrawingScaleX GPU_DrawingScaleY GPU_DrawingAngle GPU_RegionMinX GPU_RegionMinY "
    "GPU_RegionMaxX GPU_RegionMaxY GPU_RegionHotspotX GPU_RegionHotspotY SPU_Command "
    "SPU_GlobalVolume SPU_SelectedSound SPU_SelectedChannel SPU_SoundLength "
    "SPU_SoundPlayWithLoop SPU_SoundLoopStart SPU_SoundLoopEnd SPU_ChannelState "
    "SPU_ChannelAssignedSound SPU_ChannelVolume SPU_ChannelSpeed SPU_ChannelLoopEnabled "
    "SPU_ChannelPosition INP_SelectedGamepad INP_GamepadConnected INP_GamepadLeft "
    "INP_GamepadRight INP_GamepadUp INP_GamepadDown INP_GamepadButtonStart INP_GamepadButtonA "
    "INP_GamepadButtonB INP_GamepadButtonX INP_GamepadButtonY INP_GamepadButtonL "
    "INP_GamepadButtonR CAR_Connected CAR_ProgramROMSize CAR_NumberOfTextures "
    "CAR_NumberOfSounds MEM_Connected";
static int port_val[55] = {
    0x000, 0x001, 0x002, 0x003, 0x100, 0x200,
    0x201, 0x202, 0x203, 0x204, 0x205, 0x206,
    0x207, 0x208, 0x209, 0x20A, 0x20B, 0x20C,
    0x20D, 0x20E, 0x20F, 0x210, 0x211, 0x300,
    0x301, 0x302, 0x303, 0x304, 0x305, 0x306,
    0x307, 0x308, 0x309, 0x30A, 0x30B, 0x30C,
    0x30D, 0x400, 0x401, 0x402, 0x403, 0x404,
    0x405, 0x406, 0x407, 0x408, 0x409, 0x40A,
    0x40B, 0x40C, 0x500, 0x501, 0x502, 0x503,
    0x600
};
static char *pv_nm =
    "GPUCommand_ClearScreen GPUCommand_DrawRegion GPUCommand_DrawRegionZoomed "
    "GPUCommand_DrawRegionRotated GPUCommand_DrawRegionRotozoomed GPUBlendingMode_Alpha "
    "GPUBlendingMode_Add GPUBlendingMode_Subtract SPUCommand_PlaySelectedChannel "
    "SPUCommand_PauseSelectedChannel SPUCommand_StopSelectedChannel SPUCommand_PauseAllChannels "
    "SPUCommand_ResumeAllChannels SPUCommand_StopAllChannels SPUChannelState_Stopped "
    "SPUChannelState_Paused SPUChannelState_Playing";
static int pv_val[17] = {
    0x10, 0x11, 0x12, 0x13, 0x14, 0x20,
    0x21, 0x22, 0x30, 0x31, 0x32, 0x33,
    0x34, 0x35, 0x40, 0x41, 0x42
};

/* a name stored in the pool at `start`, `len` characters */
static char *kwpool;
static int   kwpool_n;

static void kw_add(char *name, int len, int kind, int cls, int val)
{
    int i, h, slot;

    if (nkw >= KWMAX)
        return;
    for (i = 0; i < len; i++)
        kwpool[kwpool_n + i] = name[i];
    kwpool[kwpool_n + len] = '\0';
    kwname[nkw] = kwpool + kwpool_n;
    kwpool_n += len + 1;
    kwkind[nkw] = kind;
    kwcls[nkw] = cls;
    kwval[nkw] = val;
    h = hash_of(name, len, 1);
    slot = h & (KWSIZE - 1);
    while (kwtab[slot] != 0)
        slot = (slot + 1) & (KWSIZE - 1);
    kwtab[slot] = nkw + 1;
    nkw++;
}

/* add every word of a space-separated list; returns how many */
static int kw_add_words(char *list, int kind, int cls0, int val0, int *vals)
{
    int p = 0, start, n = 0, c;

    for (;;) {
        while (list[p] == ' ')
            p++;
        if (list[p] == '\0')
            break;
        start = p;
        while (list[p] != ' ' && list[p] != '\0')
            p++;
        if (kind == K_OP) {
            c = opclasses[n];
            c = is_dig(c) ? c - '0' : 10;
            kw_add(list + start, p - start, K_OP, c, n);
        } else if (vals != 0) {
            kw_add(list + start, p - start, kind, 0, vals[n]);
        } else {
            kw_add(list + start, p - start, kind, cls0, val0 + n);
        }
        n++;
    }
    return n;
}

static void kw_init(void)
{
    int i;
    char nm[8];

    kwpool = (char *)os->malloc(16384);
    kwpool_n = 0;
    for (i = 0; i < KWSIZE; i++)
        kwtab[i] = 0;
    nkw = 0;
    kw_add_words(opnames, K_OP, 0, 0, (int *)0);
    kw_add("integer", 7, K_DIR, 0, 0);
    kw_add("float", 5, K_DIR, 0, 1);
    kw_add("string", 6, K_DIR, 0, 2);
    kw_add("zstring", 7, K_DIR, 0, 3);
    kw_add("pointer", 7, K_DIR, 0, 4);
    kw_add("datafile", 8, K_DIR, 0, 5);
    kw_add("datasym", 7, K_DIR, 0, 6);
    for (i = 0; i < 11; i++) {
        nm[0] = 'R';
        if (i < 10) {
            nm[1] = '0' + i;
            kw_add(nm, 2, K_REG, 0, i);
        } else {
            nm[1] = '1';
            nm[2] = '0';
            kw_add(nm, 3, K_REG, 0, i);
        }
    }
    kw_add("R11", 3, K_REG, 0, 11);
    kw_add("R12", 3, K_REG, 0, 12);
    kw_add("R13", 3, K_REG, 0, 13);
    kw_add("R14", 3, K_REG, 0, 14);
    kw_add("R15", 3, K_REG, 0, 15);
    kw_add("CR", 2, K_REG, 0, 11);
    kw_add("SR", 2, K_REG, 0, 12);
    kw_add("DR", 2, K_REG, 0, 13);
    kw_add("BP", 2, K_REG, 0, 14);
    kw_add("SP", 2, K_REG, 0, 15);
    kw_add_words(port_nm, K_PORT, 0, 0, port_val);
    kw_add_words(pv_nm, K_CONST, 0, 0, pv_val);
    kw_add("IP", 2, K_SYSREG, 0, 0);
    kw_add("IR", 2, K_SYSREG, 0, 1);
    kw_add("IV", 2, K_SYSREG, 0, 2);
    kw_add("true", 4, K_CONST, 0, 1);
    kw_add("false", 5, K_CONST, 0, 0);
    if (mode == 'p' || mode == 'd') {
        for (i = 0; i < API_MEMBERS; i++)
            kw_add(api_mname[i], slen(api_mname[i]), K_CONST, 0, api_moff[i]);
        for (i = 0; i < API_CONSTS; i++)
            kw_add(api_cname[i], slen(api_cname[i]), K_CONST, 0, api_cval[i]);
    }
}

/* the keyword spelled s[0..n-1] (any case), or -1 */
static int kw_find(char *s, int n)
{
    int slot, k, i, ok;
    char *nm;

    slot = hash_of(s, n, 1) & (KWSIZE - 1);
    while (kwtab[slot] != 0) {
        k = kwtab[slot] - 1;
        nm = kwname[k];
        ok = 1;
        for (i = 0; i < n; i++)
            if (up(nm[i]) != up(s[i])) {
                ok = 0;
                break;
            }
        if (ok && nm[n] == '\0')
            return k;
        slot = (slot + 1) & (KWSIZE - 1);
    }
    return -1;
}

static int port_known(int port)
{
    int i;

    for (i = 0; i < 55; i++)
        if (port_val[i] == port)
            return 1;
    return 0;
}

/* ---- symbols ----------------------------------------------------------------------------- */

/* the symbol spelled s[0..n-1], made if need be; its index */
static int sym_intern(char *s, int n, int make)
{
    int slot, k, i, ok, p;
    char *nm;

    slot = hash_of(s, n, 0) & (HSIZE - 1);
    k = shash[slot];
    while (k != 0) {
        nm = names + sname[k - 1];
        ok = 1;
        for (i = 0; i < n; i++)
            if (nm[i] != s[i]) {
                ok = 0;
                break;
            }
        if (ok && nm[n] == '\0')
            return k - 1;
        k = snext[k - 1];
    }
    if (!make)
        return -1;
    if (nsym >= MAXSYM || nnames + n + 1 >= NAMEMAX) {
        fatal("too many labels");
        return -1;
    }
    p = nsym++;
    sname[p] = nnames;
    for (i = 0; i < n; i++)
        names[nnames + i] = s[i];
    names[nnames + n] = '\0';
    nnames += n + 1;
    saddr[p] = 0;
    sdef[p] = 0;
    skind[p] = 0;
    sfloat[p] = 0;
    snext[p] = shash[slot];
    shash[slot] = p + 1;
    return p;
}

/* ---- numbers ------------------------------------------------------------------------------ */

/* Accumulate the digits ln[p..p+n-1] in `base`; 1 and *bits if they fit 32 bits. Two 16-bit
 * halves, so that nothing here depends on how the machine treats overflow. */
static int digits_value(int p, int n, int radix, int *bits)
{
    int hi = 0, lo = 0, i, c, d, t;

    for (i = 0; i < n; i++) {
        c = ln[p + i];
        if (is_dig(c))
            d = c - '0';
        else if (c >= 'a' && c <= 'f')
            d = c - 'a' + 10;
        else
            d = c - 'A' + 10;
        t = lo * radix + d;
        lo = t & 0xFFFF;
        t = hi * radix + ((t >> 16) & 0xFFFF);
        if (t > 0xFFFF)
            return 0;
        hi = t;
    }
    *bits = (hi << 16) | lo;
    return 1;
}

static int m_hex0x(int p)
{
    int i;

    if (ln[p] == '0' && (ln[p + 1] == 'x' || ln[p + 1] == 'X') && is_xd(ln[p + 2])) {
        i = p + 2;
        while (is_xd(ln[i]))
            i++;
        return i - p;
    }
    return 0;
}

static int m_bin(int p)
{
    int i;

    if (ln[p] == '0' && (ln[p + 1] == 'b' || ln[p + 1] == 'B') && (ln[p + 2] == '0' || ln[p + 2] == '1')) {
        i = p + 2;
        while (ln[i] == '0' || ln[i] == '1')
            i++;
        return i - p;
    }
    return 0;
}

static int m_hexh(int p)
{
    int i = p;

    while (is_xd(ln[i]))
        i++;
    if (i > p && (ln[i] == 'h' || ln[i] == 'H'))
        return i + 1 - p;
    return 0;
}

static int m_oct(int p)
{
    int i;

    if (ln[p] == '0' && ln[p + 1] >= '0' && ln[p + 1] <= '7') {
        i = p + 1;
        while (ln[i] >= '0' && ln[i] <= '7')
            i++;
        return i - p;
    }
    return 0;
}

static int m_badoct(int p)
{
    int i;

    if (ln[p] == '0' && is_dig(ln[p + 1])) {
        i = p + 1;
        while (is_dig(ln[i]))
            i++;
        return i - p;
    }
    return 0;
}

static int m_dec(int p)
{
    int i = p;

    while (is_dig(ln[i]))
        i++;
    return i - p;
}

static int m_float(int p)
{
    int i = p;

    while (is_dig(ln[i]))
        i++;
    if (i > p && ln[i] == '.' && is_dig(ln[i + 1])) {
        i++;
        while (is_dig(ln[i]))
            i++;
        return i - p;
    }
    return 0;
}

/* ---- exact decimal -> single precision ------------------------------------------------------ */

#define BL 24                   /* limbs of 16 bits */

static int bg_len(int *a)
{
    int i = BL;

    while (i > 0 && a[i - 1] == 0)
        i--;
    return i;
}

static int bg_bits(int *a)
{
    int n = bg_len(a), t, b = 0;

    if (n == 0)
        return 0;
    t = a[n - 1];
    while (t > 0) {
        b++;
        t = t >> 1;
    }
    return (n - 1) * 16 + b;
}

static void bg_mul_small(int *a, int m, int add)
{
    int i, t, carry = add;

    for (i = 0; i < BL; i++) {
        t = a[i] * m + carry;
        a[i] = t & 0xFFFF;
        carry = (t >> 16) & 0xFFFF;
    }
}

static void bg_shl(int *a, int n)
{
    int w = n / 16, b = n % 16, i, t, carry;

    if (w > 0) {
        for (i = BL - 1; i >= 0; i--)
            a[i] = (i >= w) ? a[i - w] : 0;
    }
    if (b > 0) {
        carry = 0;
        for (i = 0; i < BL; i++) {
            t = (a[i] << b) | carry;
            a[i] = t & 0xFFFF;
            carry = (t >> 16) & 0xFFFF;
        }
    }
}

static void bg_shr1(int *a)
{
    int i, carry = 0, t;

    for (i = BL - 1; i >= 0; i--) {
        t = a[i];
        a[i] = (t >> 1) | (carry << 15);
        carry = t & 1;
    }
}

static int bg_cmp(int *a, int *b)
{
    int i;

    for (i = BL - 1; i >= 0; i--) {
        if (a[i] > b[i])
            return 1;
        if (a[i] < b[i])
            return -1;
    }
    return 0;
}

static void bg_sub(int *a, int *b)
{
    int i, t, borrow = 0;

    for (i = 0; i < BL; i++) {
        t = a[i] - b[i] - borrow;
        if (t < 0) {
            t += 65536;
            borrow = 1;
        } else {
            borrow = 0;
        }
        a[i] = t;
    }
}

static int bg_zero(int *a)
{
    return bg_len(a) == 0;
}

/* The float nearest to digits ln[ip..] (all of the digits of `n` characters, among them a
 * point after `nint` of them): its bits, or -1 when it is too big. Round to nearest even. */
static int decimal_to_float(int p, int n, int nint)
{
    int num[BL], den[BL], tmp[BL];
    int i, c, nd = 0, kk, s, bn, bd, q = 0, bit, shift, rb, half, m, sticky = 0, e;

    for (i = 0; i < BL; i++) {
        num[i] = 0;
        den[i] = 0;
    }
    den[0] = 1;
    kk = 0;
    for (i = 0; i < n; i++) {
        c = ln[p + i];
        if (c == '.')
            continue;
        if (nd == 0 && c == '0') {             /* leading zeros do not count as digits */
            if (i > nint)
                kk++;
        } else if (nd < 28) {
            bg_mul_small(num, 10, c - '0');
            nd++;
            if (i > nint)
                kk++;
        } else if (i < nint) {
            if (nint > 60)
                return -1;                     /* absurdly big */
            bg_mul_small(num, 10, 0);          /* a digit beyond the 28th: a power of ten */
            if (c != '0')
                sticky = 1;
        } else if (c != '0') {
            sticky = 1;                        /* digits beyond the 28th only tip the rounding */
        }
    }
    /* kk = the digits kept after the point */
    if (kk > 60)
        return 0;                              /* far below the normal range */
    for (i = 0; i < kk; i++)
        bg_mul_small(den, 10, 0);
    if (bg_zero(num))
        return 0;
    bn = bg_bits(num);
    bd = bg_bits(den);
    s = 25 - (bn - bd);                        /* scale so that the quotient has about 25 bits */
    if (s > 0)
        bg_shl(num, s);
    else if (s < 0)
        bg_shl(den, -s);
    /* q = floor(num / den) by shift and subtract; q < 2^27 */
    for (i = 0; i < BL; i++)
        tmp[i] = den[i];
    bg_shl(tmp, 27);
    for (bit = 27; bit >= 0; bit--) {
        if (bg_cmp(num, tmp) >= 0) {
            bg_sub(num, tmp);
            q |= (1 << bit);
        }
        bg_shr1(tmp);
    }
    if (!bg_zero(num))
        sticky = 1;
    /* normalise q to 24 bits */
    shift = 0;
    m = q;
    while (m >= (1 << 24)) {
        m = m >> 1;
        shift++;
    }
    if (shift == 0) {
        rb = 0;
        half = 0;
    } else {
        rb = q & ((1 << shift) - 1);
        half = 1 << (shift - 1);
        if (rb > half || (rb == half && (sticky || (m & 1))))
            m++;
        else if (rb == half && !sticky && !(m & 1))
            m = m;
    }
    if (shift == 0 && sticky) {
        /* q had fewer than 25 bits only if the quotient was small: cannot happen by construction */
        m = m;
    }
    if (m >= (1 << 24)) {
        m = m >> 1;
        shift++;
    }
    e = 150 + shift - s;                       /* the biased exponent */
    if (e >= 255)
        return -1;
    if (e <= 0)
        return 0;                              /* below the normal range: zero */
    return (e << 23) | (m & 0x7FFFFF);
}

/* ---- the scanner ----------------------------------------------------------------------------- */

static void tok(int type, int val, int ext)
{
    if (ntok < TOKMAX - 1) {
        tt[ntok] = type;
        tv[ntok] = val;
        tx[ntok] = ext;
        ntok++;
    }
}

static void lex_fail(char *text)
{
    err(text);
    lexerr = 1;
    tok(T_BAD, 0, 0);
}

/* an escape sequence after a backslash at ln[*pp]; the character */
static int lex_escape(int *pp)
{
    int c = ln[*pp], v;

    (*pp)++;
    if (c == 'n') return '\n';
    if (c == 'r') return '\r';
    if (c == 't') return '\t';
    if (c == '\\') return '\\';
    if (c == '\'') return '\'';
    if (c == '"') return '"';
    if (c == 'x') {
        if (is_xd(ln[*pp]) && is_xd(ln[*pp + 1])) {
            digits_value(*pp, 2, 16, &v);
            *pp += 2;
            return v;
        }
        lex_fail("bad hexadecimal escape (expected 2 hex digits)");
        return 0;
    }
    warn("unknown escape character");
    return c;
}

/* a number at p (a digit, or a hex letter that may begin FFh): 0 if it is not one */
static int lex_number(int p)
{
    int l1, l2, l3, l4, l5, l6, l7, best, rule, v, ok, radix, skip, digs;

    l1 = m_hex0x(p);
    l2 = m_bin(p);
    l3 = m_hexh(p);
    l4 = m_oct(p);
    l5 = m_badoct(p);
    l6 = m_dec(p);
    l7 = m_float(p);
    best = 0;
    rule = 0;
    if (l1 > best) { best = l1; rule = 1; }
    if (l2 > best) { best = l2; rule = 2; }
    if (l3 > best) { best = l3; rule = 3; }
    if (l4 > best) { best = l4; rule = 4; }
    if (l5 > best) { best = l5; rule = 5; }
    if (l6 > best) { best = l6; rule = 6; }
    if (l7 > best) { best = l7; rule = 7; }
    if (best == 0)
        return 0;
    if (rule == 5) {
        err("invalid octal number");
        lexerr = 1;
        tok(T_BAD, 0, 0);
        return best;
    }
    if (rule == 7) {
        int nint = 0, f;

        while (is_dig(ln[p + nint]))
            nint++;
        f = decimal_to_float(p, best, nint);
        if (f == -1) {
            lex_fail("number out of range for a float");
            return best;
        }
        tok(T_NUMBER, f, 1);
        return best;
    }
    radix = 10;
    skip = 0;
    digs = best;
    if (rule == 1) { radix = 16; skip = 2; digs = best - 2; }
    else if (rule == 2) { radix = 2; skip = 2; digs = best - 2; }
    else if (rule == 3) { radix = 16; digs = best - 1; }
    else if (rule == 4) { radix = 8; skip = 1; digs = best - 1; }
    ok = digits_value(p + skip, digs, radix, &v);
    if (!ok) {
        lex_fail("number out of range for a 32-bit value");
        return best;
    }
    tok(T_NUMBER, v, 0);
    return best;
}

static void lex_line(void)
{
    int p = 0, c, n, k, len, l1, neg, v, sym, q, start, pp;
    int val;

    ntok = 0;
    ti = 0;
    lexerr = 0;
    sblen = 0;
    for (;;) {
        c = ln[p];
        while (c == ' ' || c == '\t' || c == '\r' || c == 12 || c == 11) {
            p++;
            c = ln[p];
        }
        if (c == '\0' || c == ';' || c == '\n')
            break;
        if (c == ',') { tok(T_COMMA, 0, 0); p++; continue; }
        if (c == '[') { tok(T_LBRACK, 0, 0); p++; continue; }
        if (c == ']') { tok(T_RBRACK, 0, 0); p++; continue; }
        if (c == '+') { tok(T_PLUS, 0, 0); p++; continue; }
        if (c == '-') { tok(T_MINUS, 0, 0); p++; continue; }
        if (c == '#') {
            neg = 0;
            q = p + 1;
            if (ln[q] == '+' || ln[q] == '-') {
                neg = (ln[q] == '-');
                q++;
            }
            n = m_dec(q);
            if (n == 0) {
                lex_fail("unexpected character '#'");
                p++;
                continue;
            }
            if (!digits_value(q, n, 10, &v)) {
                lex_fail("number out of range for a 32-bit value");
            } else {
                if (neg)
                    v = 0 - v;
                tok(T_NUMBER, v, 0);
            }
            p = q + n;
            continue;
        }
        if (is_dig(c)) {
            n = lex_number(p);
            p += n;
            continue;
        }
        if (c == '\'') {                       /* a character literal */
            pp = p + 1;
            if (ln[pp] == '\\') {
                pp++;
                if (ln[pp] == 'x' && is_xd(ln[pp + 1]) && is_xd(ln[pp + 2])) {
                    val = lex_escape(&pp);
                } else if (ln[pp] != '\0' && ln[pp] != '\n') {
                    val = lex_escape(&pp);
                } else {
                    val = -1;
                }
            } else if (ln[pp] != '\0' && ln[pp] != '\n' && ln[pp] != '\'') {
                val = ln[pp] & 255;
                pp++;
            } else {
                val = -1;
            }
            if (val >= 0 && ln[pp] == '\'') {
                tok(T_NUMBER, val, 0);
                p = pp + 1;
            } else {
                lex_fail("malformed character literal");
                p++;
            }
            continue;
        }
        if (c == '"') {                        /* a string */
            pp = p + 1;
            start = sblen;
            while (ln[pp] != '"' && ln[pp] != '\0' && ln[pp] != '\n') {
                if (ln[pp] == '\\') {
                    pp++;
                    if (ln[pp] == '\0' || ln[pp] == '\n')
                        break;
                    val = lex_escape(&pp);
                } else {
                    val = ln[pp];
                    pp++;
                }
                if (sblen < SBMAX - 2)
                    sbuf[sblen++] = val;
            }
            if (ln[pp] != '"') {
                lex_fail("string not terminated");
                p = pp;
                continue;
            }
            tok(T_STRING, start, sblen - start);
            p = pp + 1;
            continue;
        }
        if (is_alpha(c) || c == '_') {
            len = 0;
            while (is_idc(ln[p + len]))
                len++;
            l1 = m_hexh(p);
            if (l1 > 0 && l1 >= len && ln[p + len] != ':') {   /* FFh beats the identifier FFh */
                n = lex_number(p);
                p += n;
                continue;
            }
            if (ln[p + len] == ':') {
                if (c == '_' && len >= 2) {
                    sym = sym_intern(ln + p, len, 1);
                    tok(T_LABELDEF, sym, 0);
                    if (len < LGMAX) {                  /* the scope of the .local labels after it */
                        for (k = 0; k < len; k++)
                            lastglob[k] = ln[p + k];
                        lastglob[len] = '\0';
                        lastglob_n = len;
                    } else {
                        lastglob_n = -1;
                    }
                    p += len + 1;
                    continue;
                }
                if (c != '_') {
                    msg_where("error");
                    os->puts("label '");
                    for (k = 0; k < len; k++)
                        os->putc(ln[p + k]);
                    os->puts("' must start with an underscore\n");
                    errors++;
                    lexerr = 1;
                    tok(T_BAD, 0, 0);
                    p += len + 1;
                    continue;
                }
            }
            k = kw_find(ln + p, len);
            if (k >= 0) {
                if (kwkind[k] == K_REG)
                    tok(T_REG, kwval[k], 0);
                else if (kwkind[k] == K_SYSREG)
                    tok(T_SYSREG, kwval[k], 0);
                else if (kwkind[k] == K_PORT)
                    tok(T_PORT, kwval[k], 0);
                else if (kwkind[k] == K_CONST)
                    tok(T_NUMBER, kwval[k], 0);
                else if (kwkind[k] == K_DIR)
                    tok(T_DIR, kwval[k], 0);
                else
                    tok(T_OP, kwval[k], kwcls[k]);
                p += len;
                continue;
            }
            sym = sym_intern(ln + p, len, 0);
            if (sym >= 0 && skind[sym] == 2) {         /* a %define */
                tok(T_NUMBER, saddr[sym], sfloat[sym]);
                p += len;
                continue;
            }
            if (c == '_' && len >= 2) {
                sym = sym_intern(ln + p, len, 1);
                tok(T_LABEL, sym, 0);
                p += len;
                continue;
            }
            if (c == '_') {
                lex_fail("a label needs at least one character after '_'");
                p += len;
                continue;
            }
            msg_where("error");
            os->puts("unknown identifier '");
            for (k = 0; k < len; k++)
                os->putc(ln[p + k]);
            os->puts("'\n");
            errors++;
            lexerr = 1;
            tok(T_BAD, 0, 0);
            p += len;
            continue;
        }
        if (c == '.' && (is_alpha(ln[p + 1]) || ln[p + 1] == '_') &&
            (p == 0 || !(is_idc(ln[p - 1]) || ln[p - 1] == '.'))) {
            /* a file-local label: .name is LASTGLOBAL__name (v32as: _draw: .loop -> _draw__loop) */
            len = 0;
            while (is_idc(ln[p + 1 + len]))
                len++;
            if (lastglob_n == 0) {
                lex_fail("local label used before any global label");
                p += len + 1;
                continue;
            }
            if (lastglob_n < 0 || lastglob_n + 2 + len >= LGMAX * 2) {
                lex_fail("label name too long");
                p += len + 1;
                continue;
            }
            for (k = 0; k < lastglob_n; k++)
                lname[k] = lastglob[k];
            lname[k++] = '_';
            lname[k++] = '_';
            for (n = 0; n < len; n++)
                lname[k++] = ln[p + 1 + n];
            sym = sym_intern(lname, k, 1);
            if (sym < 0) {
                lexerr = 1;
                tok(T_BAD, 0, 0);
                p += len + 1;
                continue;
            }
            if (ln[p + 1 + len] == ':') {
                tok(T_LABELDEF, sym, 0);
                p += len + 2;
            } else {
                tok(T_LABEL, sym, 0);
                p += len + 1;
            }
            continue;
        }
        msg_where("error");
        os->puts("unexpected character\n");
        errors++;
        lexerr = 1;
        tok(T_BAD, 0, 0);
        p++;
    }
    tok(T_END, 0, 0);
}

/* ---- emitting ---------------------------------------------------------------------------------- */

static int here(void)
{
    return base + nw;
}

static int emit_word(int w)
{
    if (nw >= maxwords) {
        if (nw == maxwords)
            fatal("the program is too big for the output");
        nw++;
        return nw - 1;
    }
    outw[nw] = w;
    nw++;
    return nw - 1;
}

static void add_code_reloc(int word)
{
    if ((mode == 'p' || mode == 'd') && word < maxwords)
        crel[ncr++] = word;
}

static void add_data_reloc(int word)
{
    if ((mode == 'p' || mode == 'd') && word < maxwords) {
        DREL(ndr) = word;
        ndr++;
    }
}

/* the immediate word of an instruction or of a data directive (for a symbol, b is the N of label+N) */
static void emit_imm(int k, int b, int s)
{
    int idx;

    if (k == IM_SYM) {
        idx = emit_word(sdef[s] ? saddr[s] + b : b);
        if (skind[s] == 1) {                    /* the data label (_os) */
            add_data_reloc(idx);
        } else {
            add_code_reloc(idx);
            if (!sdef[s]) {
                if (nfix >= MAXFIX) {
                    fatal("too many forward references");
                } else {
                    fixw[nfix] = idx;
                    fixs[nfix] = s;
                    fixl[nfix] = lineno;
                    fixf[nfix] = curfile;
                    nfix++;
                }
            }
        }
    } else if (k == IM_ADDR) {
        idx = emit_word(b);
        add_code_reloc(idx);
    } else {
        emit_word(b);
    }
}

static void emit_inst(int opcode, int r1, int r2, int md, int port, int k, int b, int s)
{
    int w;

    w = ((opcode & 0x3F) << 26) | ((k != IM_NONE ? 1 : 0) << 25) | ((r1 & 15) << 21) |
        ((r2 & 15) << 17) | ((md & 7) << 14) | (port & 0x3FFF);
    emit_word(w);
    if (k != IM_NONE)
        emit_imm(k, b, s);
}

static void define_label(int s)
{
    if (sdef[s]) {
        err_name("duplicate label '", names + sname[s], "'");
        return;
    }
    saddr[s] = here();
    sdef[s] = 1;
}

/* ---- parsing a statement ------------------------------------------------------------------------ */

static int tk(void)
{
    return tt[ti];
}

static int eat(int type)
{
    if (tt[ti] == type) {
        ti++;
        return 1;
    }
    return 0;
}

static void syntax(void)
{
    if (!lexerr)
        err("syntax error");
    lexerr = 1;
}

/* [+|-] number: 1 and *bits, *fl; 0 if the tokens are not one */
static int parse_sint(int *bits, int *fl)
{
    int neg = 0, plus = 0;

    if (tk() == T_PLUS) {
        plus = 1;
        ti++;
    } else if (tk() == T_MINUS) {
        neg = 1;
        ti++;
    }
    if (tk() != T_NUMBER) {
        if (plus || neg)
            ti--;
        return 0;
    }
    *bits = tv[ti];
    *fl = tx[ti];
    ti++;
    if (neg) {
        if (*fl) {
            *bits = *bits ^ 0x80000000;
        } else {
            /* the magnitude may be at most 0x80000000 */
            if (((*bits >> 16) & 0xFFFF) > 0x8000 ||
                (((*bits >> 16) & 0xFFFF) == 0x8000 && (*bits & 0xFFFF) != 0)) {
                err("number out of range for a negative 32-bit value");
                lexerr = 1;
            }
            *bits = 0 - *bits;
        }
    }
    return 1;
}

/* a signed number as the offset of [R+n]: needs its sign */
static int parse_offs(int *bits)
{
    int fl;

    if (tk() != T_PLUS && tk() != T_MINUS)
        return 0;
    if (!parse_sint(bits, &fl))
        return 0;
    if (fl) {
        err("an integer is required here, not a float");
        lexerr = 1;
        *bits = 0;
    }
    return 1;
}

/* the +N or -N after a label (none: 0); 0 if what follows the sign is not a number */
static int parse_addend(int *add)
{
    int b, f;

    *add = 0;
    if (tk() != T_PLUS && tk() != T_MINUS)
        return 1;
    if (!parse_sint(&b, &f))
        return 0;
    if (f) {
        err("an integer is required here, not a float");
        lexerr = 1;
        b = 0;
    }
    *add = b;
    return 1;
}

static void imm_set_bits(int b)
{
    im_k = IM_BITS;
    im_b = b;
    im_s = 0;
}

/* a number or a label as the immediate (float literals are kept as they are) */
static int parse_imm_val(int *fl)
{
    int b, f;

    *fl = 0;
    if (tk() == T_LABEL) {
        im_k = IM_SYM;
        im_b = 0;
        im_s = tv[ti];
        ti++;
        return parse_addend(&im_b);
    }
    if (parse_sint(&b, &f)) {
        imm_set_bits(b);
        *fl = f;
        return 1;
    }
    return 0;
}

static void need_integer(int fl)
{
    if (fl) {
        err("an integer is required here, not a float");
        lexerr = 1;
        im_b = 0;
    }
}

/* an integer literal given to a float instruction becomes a float */
static int to_float_bits(int b, int fl)
{
    float f;

    if (fl)
        return b;
    f = (float)b;
    return *(int *)&f;
}

static void need_address(int fl)
{
    if (fl) {
        err("an address must be an integer or a label, not a float");
        lexerr = 1;
        im_b = 0;
    }
}

static int port_from(int b, int fl)
{
    if (fl) {
        err("an I/O port must be a port name or an integer, not a float");
        lexerr = 1;
        return 0;
    }
    if (((b >> 16) & 0xFFFF) != 0 || (b & 0xFFFF) > 0x3FFF)
        warn("port number does not fit in 14 bits; truncated");
    else if (!port_known(b))
        warn("not a known I/O port");
    return b & 0x3FFF;
}

/* a port: a port name or a number */
static int parse_port(int *port)
{
    int b, f;

    if (tk() == T_PORT) {
        *port = tv[ti];
        ti++;
        return 1;
    }
    if (parse_sint(&b, &f)) {
        *port = port_from(b, f);
        return 1;
    }
    return 0;
}

static int op_lea_mov_offset(int *b)
{
    return parse_offs(b);
}

static void do_mov(int op);

/* One instruction. The parse checks everything first; only then does anything get emitted. */
static void do_instruction(void)
{
    int op = tv[ti], cls = tx[ti], r1, r2, b, f, port, fl, off, hasoff;

    ti++;
    switch (cls) {
    case OC_NONE:
        if (tk() == T_END)
            emit_inst(op, 0, 0, 0, 0, IM_NONE, 0, 0);
        else
            syntax();
        return;
    case OC_R:
        if (tk() == T_REG) {
            r1 = tv[ti];
            ti++;
            if (tk() == T_END) {
                emit_inst(op, r1, 0, 0, 0, IM_NONE, 0, 0);
                return;
            }
        }
        syntax();
        return;
    case OC_RI:
    case OC_RF:
    case OC_RR:
        if (tk() != T_REG) { syntax(); return; }
        r1 = tv[ti];
        ti++;
        if (!eat(T_COMMA)) { syntax(); return; }
        if (tk() == T_REG) {
            r2 = tv[ti];
            ti++;
            if (tk() != T_END) { syntax(); return; }
            emit_inst(op, r1, r2, 0, 0, IM_NONE, 0, 0);
            return;
        }
        if (cls == OC_RR || !parse_sint(&b, &f) || tk() != T_END) { syntax(); return; }
        if (cls == OC_RI) {
            imm_set_bits(b);
            need_integer(f);
            if (lexerr)
                return;
            emit_inst(op, r1, 0, 0, 0, IM_BITS, im_b, 0);
        } else {
            emit_inst(op, r1, 0, 0, 0, IM_BITS, to_float_bits(b, f), 0);
        }
        return;
    case OC_JMP:
        if (tk() == T_REG) {
            r1 = tv[ti];
            ti++;
            if (tk() != T_END) { syntax(); return; }
            emit_inst(op, r1, 0, 0, 0, IM_NONE, 0, 0);
            return;
        }
        if (!parse_imm_val(&fl) || tk() != T_END) { syntax(); return; }
        need_address(fl);
        if (lexerr)
            return;
        emit_inst(op, 0, 0, 0, 0, im_k, im_b, im_s);
        return;
    case OC_CJMP:
        if (tk() != T_REG) { syntax(); return; }
        r1 = tv[ti];
        ti++;
        if (!eat(T_COMMA)) { syntax(); return; }
        if (tk() == T_REG) {
            r2 = tv[ti];
            ti++;
            if (tk() != T_END) { syntax(); return; }
            emit_inst(op, r1, r2, 0, 0, IM_NONE, 0, 0);
            return;
        }
        if (!parse_imm_val(&fl) || tk() != T_END) { syntax(); return; }
        need_address(fl);
        if (lexerr)
            return;
        emit_inst(op, r1, 0, 0, 0, im_k, im_b, im_s);
        return;
    case OC_LEA:
        if (tk() != T_REG) { syntax(); return; }
        r1 = tv[ti];
        ti++;
        if (!eat(T_COMMA) || !eat(T_LBRACK) || tk() != T_REG) { syntax(); return; }
        r2 = tv[ti];
        ti++;
        hasoff = op_lea_mov_offset(&off);
        if (!eat(T_RBRACK) || tk() != T_END) { syntax(); return; }
        if (lexerr)
            return;
        if (hasoff && off != 0)
            emit_inst(op, r1, r2, 0, 0, IM_BITS, off, 0);
        else
            emit_inst(op, r1, r2, 0, 0, IM_NONE, 0, 0);
        return;
    case OC_IN:
        if (tk() != T_REG) { syntax(); return; }
        r1 = tv[ti];
        ti++;
        if (!eat(T_COMMA) || !parse_port(&port) || tk() != T_END) { syntax(); return; }
        if (lexerr)
            return;
        emit_inst(op, r1, 0, 0, port, IM_NONE, 0, 0);
        return;
    case OC_OUT:
        if (!parse_port(&port) || !eat(T_COMMA)) { syntax(); return; }
        if (tk() == T_REG) {
            r2 = tv[ti];
            ti++;
            if (tk() != T_END) { syntax(); return; }
            if (lexerr)
                return;
            emit_inst(op, 0, r2, 0, port, IM_NONE, 0, 0);
            return;
        }
        if (!parse_sint(&b, &f) || tk() != T_END) { syntax(); return; }
        if (lexerr)
            return;
        emit_inst(op, 0, 0, 0, port, IM_BITS, b, 0);
        return;
    }
    do_mov(op);
}

/* MOV: its eight addressing modes, and the internal registers IP, IR, IV */
static void do_mov(int op)
{
    int r1, r2, b, f, fl, off, hasoff, sys;

    if (tk() == T_SYSREG) {                     /* MOV IP|IR|IV, ... */
        sys = tv[ti];
        ti++;
        if (!eat(T_COMMA)) { syntax(); return; }
        if (tk() == T_REG) {
            r2 = tv[ti];
            ti++;
            if (tk() != T_END) { syntax(); return; }
            if (sys == 0)
                emit_inst(2, r2, 0, 0, 0, IM_NONE, 0, 0);               /* JMP Rn */
            else if (sys == 1)
                emit_inst(op, 0, r2, 5, 0, IM_ADDR, here() + 2, 0);     /* MOV [A+2], Rn */
            else
                emit_inst(op, 0, r2, 5, 0, IM_ADDR, here() + 3, 0);     /* MOV [A+3], Rn */
            return;
        }
        if (!parse_imm_val(&fl) || tk() != T_END) { syntax(); return; }
        if (sys != 0) {
            err("IR and IV can only be written from a register");
            return;
        }
        need_address(fl);
        if (lexerr)
            return;
        emit_inst(2, 0, 0, 0, 0, im_k, im_b, im_s);                    /* JMP imm */
        return;
    }
    if (tk() == T_LBRACK) {                     /* MOV [..], Rn */
        ti++;
        if (tk() == T_REG) {
            r1 = tv[ti];
            ti++;
            hasoff = parse_offs(&off);
            if (!eat(T_RBRACK) || !eat(T_COMMA) || tk() != T_REG) { syntax(); return; }
            r2 = tv[ti];
            ti++;
            if (tk() != T_END) { syntax(); return; }
            if (lexerr)
                return;
            if (hasoff && off != 0)
                emit_inst(op, r1, r2, 7, 0, IM_BITS, off, 0);
            else
                emit_inst(op, r1, r2, 6, 0, IM_NONE, 0, 0);
            return;
        }
        if (!parse_imm_val(&fl) || !eat(T_RBRACK) || !eat(T_COMMA) || tk() != T_REG) { syntax(); return; }
        r2 = tv[ti];
        ti++;
        if (tk() != T_END) { syntax(); return; }
        need_address(fl);
        if (lexerr)
            return;
        emit_inst(op, 0, r2, 5, 0, im_k, im_b, im_s);
        return;
    }
    if (tk() != T_REG) { syntax(); return; }
    r1 = tv[ti];
    ti++;
    if (!eat(T_COMMA)) { syntax(); return; }
    if (tk() == T_SYSREG) {                     /* MOV Rn, IP|IR|IV */
        sys = tv[ti];
        ti++;
        if (tk() != T_END) { syntax(); return; }
        if (sys == 2) {
            err("cannot read IV: it would be the immediate of this very instruction");
            return;
        }
        if (sys == 0)
            emit_inst(op, r1, 0, 0, 0, IM_ADDR, here() + 2, 0);
        else
            emit_inst(op, r1, 0, 0, 0, IM_BITS, (op << 26) | (1 << 25) | ((r1 & 15) << 21), 0);
        return;
    }
    if (tk() == T_REG) {                        /* MOV Rn, Rm */
        r2 = tv[ti];
        ti++;
        if (tk() != T_END) { syntax(); return; }
        emit_inst(op, r1, r2, 1, 0, IM_NONE, 0, 0);
        return;
    }
    if (tk() == T_LBRACK) {                     /* MOV Rn, [..] */
        ti++;
        if (tk() == T_REG) {
            r2 = tv[ti];
            ti++;
            hasoff = parse_offs(&off);
            if (!eat(T_RBRACK) || tk() != T_END) { syntax(); return; }
            if (lexerr)
                return;
            if (hasoff && off != 0)
                emit_inst(op, r1, r2, 4, 0, IM_BITS, off, 0);
            else
                emit_inst(op, r1, r2, 3, 0, IM_NONE, 0, 0);
            return;
        }
        if (!parse_imm_val(&fl) || !eat(T_RBRACK) || tk() != T_END) { syntax(); return; }
        need_address(fl);
        if (lexerr)
            return;
        emit_inst(op, r1, 0, 2, 0, im_k, im_b, im_s);
        return;
    }
    if (!parse_imm_val(&fl) || tk() != T_END) { syntax(); return; }
    emit_inst(op, r1, 0, 0, 0, im_k, im_b, im_s);
}

/* ---- data directives ------------------------------------------------------------------------------- */

static int datafile_open(char *path)
{
    char full[DOS_MAX_PATH + 40];
    int i, last = -1, h;

    if (curfile != 0) {
        for (i = 0; curfile[i] != '\0'; i++)
            if (curfile[i] == '\\' || curfile[i] == '/' || curfile[i] == ':')
                last = i;
    }
    if (last >= 0 && path[0] != '\\' && path[0] != '/' && path[1] != ':') {
        for (i = 0; i <= last && i < DOS_MAX_PATH; i++)
            full[i] = curfile[i];
        full[i] = '\0';
        sappend(full, path);
        h = os->fopen(full, 0);
        if (h >= 0)
            return h;
    }
    return os->fopen(path, 0);
}

static void do_datafile(int start, int len)
{
    char path[DOS_MAX_PATH + 4];
    int i, h, c, w, got;

    if (len == 0 || len > DOS_MAX_PATH) {
        err("invalid data file path");
        return;
    }
    for (i = 0; i < len; i++)
        path[i] = sbuf[start + i];
    path[len] = '\0';
    h = datafile_open(path);
    if (h < 0) {
        err_name("cannot open data file \"", path, "\"");
        return;
    }
    w = 0;
    got = 0;
    while ((c = os->fgetc(h)) >= 0) {
        w |= (c & 255) << (8 * got);
        got++;
        if (got == 4) {
            emit_word(w);
            w = 0;
            got = 0;
        }
    }
    os->fclose(h);
    if (got != 0)
        err_name("data file \"", path, "\" size must be a multiple of 4 bytes");
}

/* items of integer / float / pointer directives */
static void do_directive(void)
{
    int dir = tv[ti], b, f, n = 0, i, k, bs[TOKMAX], ks[TOKMAX], ss[TOKMAX], w;

    ti++;
    if (dir == 6) {                             /* datasym NAME: the base of the data, value 0 */
        if (tk() != T_LABEL) { syntax(); return; }
        k = tv[ti];
        ti++;
        if (tk() != T_END) { syntax(); return; }
        if (lexerr)
            return;
        if (sdef[k] && skind[k] != 1) {
            err_name("label '", names + sname[k], "' is already defined, it cannot be a datasym");
            return;
        }
        skind[k] = 1;
        sdef[k] = 1;
        saddr[k] = 0;
        return;
    }
    if (dir == 2 || dir == 3 || dir == 5) {
        if (tk() != T_STRING) { syntax(); return; }
        b = tv[ti];
        n = tx[ti];
        ti++;
        if (tk() != T_END) { syntax(); return; }
        if (lexerr)
            return;
        if (dir == 2) {                         /* string: a word per character, then 0 */
            for (i = 0; i < n; i++)
                emit_word(sbuf[b + i] & 255);
            emit_word(0);
        } else if (dir == 3) {                  /* zstring: four bytes a word, then 0 */
            w = 0;
            for (i = 0; i < ((n + 1 + 3) / 4) * 4; i++) {
                k = (i < n) ? (sbuf[b + i] & 255) : 0;
                w |= k << (8 * (i % 4));
                if (i % 4 == 3) {
                    emit_word(w);
                    w = 0;
                }
            }
        } else {
            do_datafile(b, n);
        }
        return;
    }
    /* integer, float, pointer: a comma-separated list */
    for (;;) {
        if (n >= TOKMAX - 2) { syntax(); return; }
        if (dir == 4) {
            if (tk() != T_LABEL) { syntax(); return; }
            ks[n] = IM_SYM;
            ss[n] = tv[ti];
            ti++;
            if (!parse_addend(&bs[n])) { syntax(); return; }
        } else {
            if (!parse_sint(&b, &f)) { syntax(); return; }
            if (dir == 0) {
                if (f) {
                    err("an integer is required here, not a float");
                    lexerr = 1;
                    b = 0;
                }
            } else {
                b = to_float_bits(b, f);
            }
            ks[n] = IM_BITS;
            bs[n] = b;
            ss[n] = 0;
        }
        n++;
        if (!eat(T_COMMA))
            break;
    }
    if (tk() != T_END) { syntax(); return; }
    if (lexerr)
        return;
    for (i = 0; i < n; i++)
        emit_imm(ks[i], bs[i], ss[i]);
}

/* %define NAME value */
static void do_define(int p)
{
    int len = 0, sym, b, f;

    while (ln[p] == ' ' || ln[p] == '\t')
        p++;
    while (is_idc(ln[p + len]))
        len++;
    if (len == 0 || is_dig(ln[p])) {
        err("%define needs a name");
        return;
    }
    sym = sym_intern(ln + p, len, 1);
    if (sym < 0)
        return;
    /* the rest of the line is lexed as an ordinary line */
    {
        int i;
        for (i = 0; ln[p + len + i - 1] != '\0'; i++)
            ln[i] = ln[p + len + i];
        ln[i] = '\0';
    }
    lex_line();
    ti = 0;
    if (!parse_sint(&b, &f) || tk() != T_END) {
        syntax();
        return;
    }
    if (lexerr)
        return;
    if (sdef[sym] && skind[sym] != 2) {
        err("a label of that name already exists");
        return;
    }
    skind[sym] = 2;
    sdef[sym] = 1;
    saddr[sym] = b;
    sfloat[sym] = f;
}

/* is symbol s spelled w? */
static int name_is(int s, char *w)
{
    char *n = names + sname[s];
    int i;

    for (i = 0; w[i] != '\0'; i++)
        if (n[i] != w[i])
            return 0;
    return n[i] == '\0';
}

/* the % directive at ln[p] (after the %) is `word` (lowercase), followed by a blank or the end */
static int pct_is(int p, char *word)
{
    int i, c;

    for (i = 0; word[i] != '\0'; i++) {
        c = ln[p + i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c != word[i])
            return 0;
    }
    c = ln[p + i];
    return c == ' ' || c == '\t' || c == '\0' || c == ';';
}

/* %ifdef NAME / %ifndef NAME at ln[p] (after the directive): is NAME a %define? -1 on error */
static int cond_name(int p)
{
    int len = 0, start, sym;

    while (ln[p] == ' ' || ln[p] == '\t')
        p++;
    start = p;
    while (is_idc(ln[p + len]))
        len++;
    if (len == 0 || is_dig(ln[p])) {
        err("%ifdef and %ifndef need a name");
        return -1;
    }
    p += len;
    while (ln[p] == ' ' || ln[p] == '\t')
        p++;
    if (ln[p] != '\0' && ln[p] != ';') {
        err("unexpected text after the name");
        return -1;
    }
    sym = sym_intern(ln + start, len, 0);
    return (sym >= 0 && skind[sym] == 2 && sdef[sym]) ? 1 : 0;
}

/* one source line */
static void do_line(void)
{
    int p = 0, skipping, d, s;

    while (ln[p] == ' ' || ln[p] == '\t')
        p++;
    skipping = ncond > 0 && cskip[ncond - 1];
    if (ln[p] == '%') {
        if (pct_is(p + 1, "ifdef") || pct_is(p + 1, "ifndef")) {
            d = (ln[p + 3] == 'n' || ln[p + 3] == 'N');      /* %ifndef */
            s = 0;
            if (!skipping) {
                s = cond_name(p + (d ? 7 : 6));
                if (s == -1)
                    s = 0;                                  /* an error: take it as false */
                else
                    s = (s == 1) != d;
            }
            if (ncond >= CONDMAX) {
                err("%ifdef nested too deeply");
                return;
            }
            cpar[ncond] = skipping;
            cskip[ncond] = skipping || !s;
            celse[ncond] = 0;
            ncond++;
        } else if (pct_is(p + 1, "else")) {
            if (ncond == 0 || celse[ncond - 1]) {
                err(ncond == 0 ? "%else without %ifdef" : "a second %else");
                return;
            }
            celse[ncond - 1] = 1;
            cskip[ncond - 1] = cpar[ncond - 1] || !cskip[ncond - 1];
        } else if (pct_is(p + 1, "endif")) {
            if (ncond == 0) {
                err("%endif without %ifdef");
                return;
            }
            ncond--;
        } else if (skipping) {
            return;                                 /* a skipped block drops every line */
        } else if (pct_is(p + 1, "define") && ln[p + 7] != '\0' && ln[p + 7] != ';') {
            do_define(p + 7);
        } else {
            err("unknown % directive");
        }
        return;
    }
    if (skipping)
        return;
    lex_line();
    ti = 0;
    while (tk() == T_LABELDEF) {
        define_label(tv[ti]);
        ti++;
    }
    if (lexerr)
        return;
    if (tk() == T_END)
        return;
    if (tk() == T_OP && tv[ti] == 3 && nw == START_WORDS && noinit_sym == 0 && (mode == 'p' || mode == 'd') &&
        tt[ti + 1] == T_LABEL && tt[ti + 2] == T_END && name_is(tv[ti + 1], "__function_main")) {
        /* compiler output whose start section has no initializer call: add the empty one, as v32mod does */
        noinit_sym = sym_intern("__v32mod_noinit", 15, 1) + 1;
        if (noinit_sym > 0)
            emit_inst(3, 0, 0, 0, 0, IM_SYM, 0, noinit_sym - 1);
    }
    if (tk() == T_OP)
        do_instruction();
    else if (tk() == T_DIR)
        do_directive();
    else
        syntax();
}

/* ---- files ---------------------------------------------------------------------------------------------- */

/* read a line; its length, or -1 at the end of the file */
static int read_line(int h)
{
    int n = 0, c;

    for (;;) {
        c = os->fgetc(h);
        if (c < 0) {
            if (n == 0)
                return -1;
            break;
        }
        if (c == '\n')
            break;
        if (c == '\r')
            continue;
        if (n < LNMAX - 2)
            ln[n++] = c;
        else if (n == LNMAX - 2) {
            err("line too long");
            n++;
        }
    }
    if (n > LNMAX - 2)
        n = LNMAX - 2;
    ln[n] = '\0';
    return n;
}

static void assemble_file(char *name)
{
    int h;

    h = os->fopen(name, 0);
    if (h < 0) {
        os->puts("ASM: ");
        os->print_error();
        errors++;
        openfail = 1;
        return;
    }
    curfile = name;
    lineno = 0;
    ncond = 0;
    while (read_line(h) >= 0) {
        lineno++;
        do_line();
    }
    if (ncond > 0)
        err("%ifdef without %endif");
    ncond = 0;
    os->fclose(h);
}

static int wfail;                /* a write failed (a full volume): write_output takes the file away again */

static void put32(int h, int v)
{
    if (os->fputc(h, v & 255) < 0 || os->fputc(h, (v >> 8) & 255) < 0 ||
        os->fputc(h, (v >> 16) & 255) < 0 || os->fputc(h, (v >> 24) & 255) < 0)
        wfail = 1;
}

/* the end of write_output: 1 when every byte and the close went well; otherwise the error is printed
 * and the partial file deleted, so that a failed assembly never leaves an output */
static int write_done(int h, char *name)
{
    if (os->fclose(h) < 0)
        wfail = 1;
    if (!wfail)
        return 1;
    os->puts("ASM: ");
    os->print_error();
    os->delete(name);
    return 0;
}

static int write_output(char *name, int dwords)
{
    int h, i, sum, kind;

    wfail = 0;
    h = os->fopen(name, 1);
    if (h < 0) {
        os->puts("ASM: ");
        os->print_error();
        return 0;
    }
    if (mode == 'c' || mode == 'b') {
        os->fputc(h, 'V');
        os->fputc(h, '3');
        os->fputc(h, '2');
        os->fputc(h, '-');
        os->fputc(h, 'V');
        os->fputc(h, 'B');
        os->fputc(h, 'I');
        os->fputc(h, 'N');
        put32(h, nw);
        for (i = 0; i < nw; i++)
            put32(h, outw[i]);
        return write_done(h, name);
    }
    kind = (mode == 'd') ? 1 : 2;
    sum = 0;
    for (i = 0; i < nw; i++)
        sum += outw[i];
    for (i = 0; i < ncr; i++)
        sum += crel[i];
    for (i = 0; i < ndr; i++)
        sum += DREL(i);
    put32(h, 0x4D323356);                       /* V32M */
    put32(h, 1);
    put32(h, kind);
    put32(h, api_want);
    put32(h, nw);
    put32(h, dwords);                           /* data words */
    put32(h, ncr);
    put32(h, ndr);
    put32(h, sum);
    for (i = 0; i < nw; i++)
        put32(h, outw[i]);
    for (i = 0; i < ncr; i++)
        put32(h, crel[i]);
    for (i = 0; i < ndr; i++)
        put32(h, DREL(i));
    return write_done(h, name);
}

static void default_output(char *out)
{
    int i, last = -1, dot = -1, j = 0;
    char *s = srcname[0];

    for (i = 0; s[i] != '\0'; i++) {
        if (s[i] == '\\' || s[i] == '/' || s[i] == ':') {
            last = i;
            dot = -1;
        } else if (s[i] == '.') {
            dot = i;
        }
    }
    i = last + 1;
    while (s[i] != '\0' && i != dot && j < 40) {
        out[j++] = s[i];
        i++;
    }
    out[j] = '\0';
    if (mode == 'p')
        sappend(out, ".COM");
    else if (mode == 'd')
        sappend(out, ".SYS");
    else
        sappend(out, ".VBN");
}

static void usage(void)
{
    os->puts("ASM: the Vircon32 assembler.  ASM [options] file.asm [more.asm ...]\n");
    os->puts("  -p  program module (.COM, the default)   -d  driver module (.SYS)\n");
    os->puts("  -c  cartridge VBIN   -b  BIOS VBIN   -o FILE  output   -a N  API version   -l  labels\n");
    os->puts("A module needs  _main:  ...  ret ;  see examples\\HELLO.ASM and docs\\MODULES.md.\n");
}

/* the command line: options and file names, separated by spaces */
static int parse_args(char *args)
{
    int p = 0, n, i;
    static char argbuf[256];

    mode = 'p';
    api_want = DOSAPI_VERSION;
    want_labels = 0;
    nsrc = 0;
    outname = 0;
    n = slen(args);
    if (n > 250)
        n = 250;
    for (i = 0; i < n; i++)
        argbuf[i] = args[i];
    argbuf[n] = '\0';
    for (;;) {
        while (argbuf[p] == ' ')
            p++;
        if (argbuf[p] == '\0')
            break;
        i = p;
        while (argbuf[p] != ' ' && argbuf[p] != '\0')
            p++;
        if (argbuf[p] != '\0') {
            argbuf[p] = '\0';
            p++;
        }
        if (argbuf[i] == '-' && argbuf[i + 1] != '\0') {
            n = up(argbuf[i + 1]);
            if (n == 'P' || n == 'D' || n == 'C' || n == 'B') {
                mode = n + 32;
            } else if (n == 'L') {
                want_labels = 1;
            } else if (n == 'O' || n == 'A') {
                while (argbuf[p] == ' ')
                    p++;
                if (argbuf[p] == '\0') {
                    os->puts("ASM: -o and -a need a value\n");
                    return 0;
                }
                i = p;
                while (argbuf[p] != ' ' && argbuf[p] != '\0')
                    p++;
                if (argbuf[p] != '\0') {
                    argbuf[p] = '\0';
                    p++;
                }
                if (n == 'O') {
                    outname = argbuf + i;
                } else {
                    api_want = 0;
                    while (is_dig(argbuf[i])) {
                        api_want = api_want * 10 + (argbuf[i] - '0');
                        i++;
                    }
                }
            } else {
                os->puts("ASM: unknown option ");
                os->puts(argbuf + i);
                os->putc('\n');
                return 0;
            }
        } else {
            if (nsrc < 16)
                srcname[nsrc++] = argbuf + i;
        }
    }
    if (nsrc == 0) {
        usage();
        return 0;
    }
    return 1;
}

static void show_labels(void)
{
    int i, a, d, sh;

    for (i = 0; i < nsym; i++) {
        if (skind[i] != 0 || !sdef[i])
            continue;
        os->puts(names + sname[i]);
        os->puts("  ");
        a = saddr[i];
        os->puts("0x");
        for (sh = 28; sh >= 0; sh -= 4) {
            d = (a >> sh) & 15;
            os->putc(d < 10 ? '0' + d : 'A' + d - 10);
        }
        os->putc('\n');
    }
}

/* compiler output brings its own start section: take out the one ASM wrote (START_WORDS words,
 * code relocations 1 and 3); 0 if what is left does not begin with one */
static int drop_start(void)
{
    int i;

    for (i = START_WORDS; i < nw; i++)
        outw[i - START_WORDS] = outw[i];
    nw -= START_WORDS;
    for (i = 2; i < ncr; i++) {
        crel[i - 2] = crel[i] - START_WORDS;
        outw[crel[i - 2]] -= START_WORDS;
    }
    ncr -= 2;
    for (i = 0; i < ndr; i++)
        DREL(i) -= START_WORDS;
    for (i = 0; i < nsym; i++)
        if (skind[i] == 0 && sdef[i])
            saddr[i] -= START_WORDS;
    /* what v32mod checks: words 1 and 3 (call init, call main) are the first code addresses */
    return nw >= 5 && ncr >= 2 && crel[0] == 1 && crel[1] == 3;
}

/* the module's data words: the C sentinel's address + 1, else past the highest data word referred to */
static int data_words(void)
{
    int s, i, g, d = 1;

    s = sym_intern("global___v32mod_end", 19, 0);
    if (s >= 0 && skind[s] == 2 && sdef[s])
        return saddr[s] + 1;
    for (i = 0; i < ndr; i++) {
        g = outw[DREL(i)];
        if (g >= d)
            d = g + 1;
    }
    if (d > MOD_MAX_WORDS || d < 1) {
        fatal("the module's data is too big");
        d = 1;
    }
    return d;
}

void main(void)
{
    char outbuf[56];
    int i, s, mainsym = 0, osym, ok = 1, size, module, cmode, dwords = 1;

    os->set_errorlevel(0);
    if (!parse_args(os->args)) {
        os->set_errorlevel(1);                  /* a bad option, or no source file */
        return;
    }
    module = (mode == 'p' || mode == 'd');
    base = (mode == 'b') ? BIOS_BASE : CODE_BASE;
    ln = (char *)os->malloc(LNMAX);
    sbuf = (char *)os->malloc(SBMAX);
    names = (char *)os->malloc(NAMEMAX);
    fixw = (int *)os->malloc(MAXFIX);
    fixs = (int *)os->malloc(MAXFIX);
    fixl = (int *)os->malloc(MAXFIX);
    fixf = (char **)os->malloc(MAXFIX);
    sname = (int *)os->malloc(MAXSYM);
    saddr = (int *)os->malloc(MAXSYM);
    sdef = (int *)os->malloc(MAXSYM);
    skind = (int *)os->malloc(MAXSYM);
    sfloat = (int *)os->malloc(MAXSYM);
    snext = (int *)os->malloc(MAXSYM);
    shash = (int *)os->malloc(HSIZE);
    lastglob = (char *)os->malloc(LGMAX);
    lname = (char *)os->malloc(LGMAX * 2 + 4);
    outw = 0;
    crel = 0;
    kwpool = 0;
    if (module) {
        /* the image and the relocations (one buffer for both kinds): as big as the loader takes,
         * or as big as memory allows */
        for (size = MOD_WORDS; ; size = size / 2) {
            outw = (int *)os->malloc(size + 16);
            crel = (int *)os->malloc(size + 16);
            if ((outw != 0 && crel != 0) || size <= MOD_MIN)
                break;
            if (outw != 0)
                os->free(outw);
            if (crel != 0)
                os->free(crel);
            outw = 0;
            crel = 0;
        }
        maxwords = size + START_WORDS;          /* compiler output drops ASM's start section again */
        relcap = size + 16;
    } else {
        size = VBIN_WORDS;
        maxwords = size;
        outw = (int *)os->malloc(maxwords + 16);
        crel = (int *)os->malloc(16);           /* relocations: modules only */
        relcap = 16;
    }
    if (ln == 0 || sbuf == 0 || names == 0 || outw == 0 || fixw == 0 || fixs == 0 || fixl == 0 ||
        fixf == 0 || sname == 0 || saddr == 0 || sdef == 0 || skind == 0 || sfloat == 0 ||
        snext == 0 || shash == 0 || crel == 0 || lastglob == 0 || lname == 0) {
        os->puts("ASM: not enough memory\n");
        ok = 0;
        goto done;
    }
    for (i = 0; i < HSIZE; i++)
        shash[i] = 0;
    nsym = 0;
    nnames = 0;
    nw = 0;
    ncr = 0;
    ndr = 0;
    nfix = 0;
    errors = 0;
    warnings = 0;
    openfail = 0;
    curfile = 0;
    lineno = 0;
    lastglob_n = 0;
    ncond = 0;
    noinit_sym = 0;
    kw_init();

    if (module) {
        /* the entry code the loader expects: call init, call main, hlt; init is a bare ret
         * (taken out again at the end if the source has no _main but a start section of its own) */
        osym = sym_intern("_os", 3, 1);
        skind[osym] = 1;
        sdef[osym] = 1;
        saddr[osym] = 0;
        mainsym = sym_intern("_main", 5, 1);
        emit_word((3 << 26) | (1 << 25));       /* call init */
        emit_imm(IM_ADDR, base + 5, 0);
        emit_word((3 << 26) | (1 << 25));       /* call main */
        emit_imm(IM_SYM, 0, mainsym);
        emit_word(0);                           /* hlt */
        emit_word(4 << 26);                     /* init: ret */
    }

    for (s = 0; s < nsrc; s++)
        assemble_file(srcname[s]);
    if (noinit_sym > 0 && !openfail) {
        curfile = 0;
        define_label(noinit_sym - 1);           /* the empty initializer, at the end (v32mod's place) */
        emit_word(4 << 26);
    }
    cmode = module && !sdef[mainsym];

    /* the second pass: forward references (not when a file was missing: that error says it all) */
    for (i = 0; i < nfix && !openfail; i++) {
        if (cmode && i == 0)
            continue;                           /* the call _main of ASM's start section */
        if (sdef[fixs[i]] && skind[fixs[i]] == 1) {
            curfile = fixf[i];
            lineno = fixl[i];
            err_name("datasym '", names + sname[fixs[i]], "' is used before it is declared");
        } else if (sdef[fixs[i]]) {
            if (fixw[i] < maxwords)
                outw[fixw[i]] += saddr[fixs[i]];
        } else {
            curfile = fixf[i];
            lineno = fixl[i];
            err_name("undefined label '", names + sname[fixs[i]], "'");
        }
    }
    curfile = 0;
    if (module && !openfail && nw <= maxwords) {
        if (cmode && !drop_start())
            fatal("a module needs a _main label, or a start section of its own (call init / call main / hlt)");
        dwords = data_words();
        s = sym_intern("global_os", 9, 0);
        if (s >= 0 && skind[s] == 2 && sdef[s] && saddr[s] != 0)
            fatal("`os` is not the first global (dosmod.h must declare it first)");
    }
    if (nw > size) {
        fatal("the program is too big for the output");
    }
    if (want_labels)
        show_labels();
    if (errors > 0) {
        os->putd(errors);
        os->puts(" error(s); nothing written.\n");
        ok = 0;
    } else {
        if (outname == 0) {
            default_output(outbuf);
            outname = outbuf;
        }
        ok = write_output(outname, dwords);
        if (ok) {
            os->putd(nw);
            os->puts(" words");
            if (module) {
                os->puts(", ");
                os->putd(ncr);
                os->puts(" code and ");
                os->putd(ndr);
                os->puts(" data relocations");
            }
            if (warnings > 0) {
                os->puts(", ");
                os->putd(warnings);
                os->puts(" warning(s)");
            }
            os->puts(" -> ");
            os->puts(outname);
            os->putc('\n');
        }
    }
done:
    if (!ok)
        os->set_errorlevel(1);                  /* IF ERRORLEVEL 1: nothing was written */
    if (ln != 0) os->free(ln);
    if (sbuf != 0) os->free(sbuf);
    if (names != 0) os->free(names);
    if (outw != 0) os->free(outw);
    if (fixw != 0) os->free(fixw);
    if (fixs != 0) os->free(fixs);
    if (fixl != 0) os->free(fixl);
    if (fixf != 0) os->free(fixf);
    if (sname != 0) os->free(sname);
    if (saddr != 0) os->free(saddr);
    if (sdef != 0) os->free(sdef);
    if (skind != 0) os->free(skind);
    if (sfloat != 0) os->free(sfloat);
    if (snext != 0) os->free(snext);
    if (shash != 0) os->free(shash);
    if (crel != 0) os->free(crel);
    if (lastglob != 0) os->free(lastglob);
    if (lname != 0) os->free(lname);
    if (kwpool != 0) os->free(kwpool);
}
