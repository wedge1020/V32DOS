/* ****************************************************************************
 *  basic.c -- the V32DOS BASIC interpreter, phase 1: the language core.
 *
 *  A QBasic-flavoured BASIC, one statement per line (':' separates
 *  statements on a line), run with:
 *
 *      BASIC file.BAS
 *
 *  from any V32DOS device (MEM:, RAM:, CART:). Lines are read whole
 *  through the DOS file layer; an optional leading number is the line
 *  number (for GOTO/GOSUB); programs run from the first line to the
 *  last, or to END.
 *
 *  Phase 1 has the language: variables (the QBasic suffixes % & ! # $,
 *  DEFINT/DEFSNG/DEFDBL/DEFSTR ranges, default type single), one
 *  dimension arrays (DIM bounds, or auto-dimensioned 0..10 on first
 *  use), full expressions (float math on the Vircon32 hardware,
 *  integer division \, MOD, ^, NOT/AND/OR as QBasic's bitwise -1/0
 *  logic, string concatenation and comparison), and the statements:
 *
 *    REM ' LET PRINT (with TAB and SPC) INPUT IF/THEN/ELSE (single
 *    line or block, with ELSEIF and END IF) FOR/TO/STEP/NEXT WHILE/WEND
 *    DO/LOOP (top or bottom test, EXIT DO) SELECT CASE (values, TO
 *    ranges, IS relations, CASE ELSE) GOTO GOSUB/RETURN DIM SWAP
 *    RANDOMIZE CLS LOCATE EXIT FOR STOP END, and (20261213) CONST DATA READ
 *    RESTORE SLEEP MID$ (as a statement) LINE INPUT, and the file statements OPEN
 *    CLOSE PRINT# WRITE# INPUT# LINE INPUT#
 *
 *  and the functions RND INT ABS SGN SIN COS TAN SQR ATN FIX LEN LEFT$
 *  RIGHT$ MID$ CHR$ ASC VAL STR$ UCASE$ LCASE$ SPACE$ STRING$ INSTR
 *  INKEY$ TIMER LTRIM$ RTRIM$ HEX$ OCT$ CINT CLNG INPUT$ EOF. INKEY$ returns one character for each arrow key (up
 *  CHR$(30), down 31, left 29, right 28: a string cannot hold the NUL of
 *  QBasic's CHR$(0)+CHR$(72)) and paces the program to
 *  the frame rate, like the games expect. TIMER counts seconds from
 *  the start of the program.
 *
 *  Graphics (see gfx.h and basgfx.h): SCREEN 0/9, COLOR, PALETTE, PSET,
 *  POINT(), LINE (B, BF), CIRCLE (arcs, aspect), PAINT, GET, PUT.
 *  Sound (snd.h): PLAY (the whole QBasic music language), SOUND, BEEP.
 *
 *  Not yet (the later phases): SUB/FUNCTION, random-access files. The known divergences from QBasic:
 *
 *    - arrays have ONE dimension for now; a second is an error,
 *    - ^ only takes whole number exponents,
 *    - GOSUB must be the last statement on its line,
 *    - GOTO/GOSUB take line numbers only (no labels),
 *    - strings are only freed when a variable is re-assigned, so a
 *      program that churns strings in a loop slowly leaks,
 *    - ESC (or Ctrl-C) during INPUT aborts the program ("Break");
 *      Ctrl-C stops a running program between lines ("Break in line N"),
 *    - INKEY$ needs the v32kbd device: with the gamepad on-screen
 *      keyboard it returns "" (it cannot be polled).
 *
 *  Design: lines are kept as text and re-lexed each pass (a line is
 *  lexed into a token array; a recursive descent parser evaluates
 *  expressions; statements are interpreted directly). That is fast
 *  enough for the intended games at 60 fps, and it keeps the whole
 *  interpreter small and readable. Numeric expressions compute in
 *  floats; BT_INT variables round on assignment, as QBasic does.
 *
 *  As a program of its own (C:\DOS\BASIC.COM, a loadable module: see
 *  mod/dosmod.h) it reaches V32DOS only through the API table. gfx.h and snd.h
 *  (the pixel screen and the tone player) and basgfx.h (the statements that use
 *  them) are part of it. Needs API version 10.
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"
#include "math.h"
#include "video.h"
#include "audio.h"
#include "time.h"

/* ---- what a module has instead of the libc and the terminal ------------------------------
 * The interpreter was written inside V32DOS, where these were functions of the libc and of
 * V32DOS itself. As a module it reaches the same things through the API table. */
#define NULL                0
#define malloc              os->malloc
#define free                os->free
#define V32TERM_ROWS        DOS_ROWS
#define V32TERM_COLS        DOS_COLS
#define V32TERM_INK(n)      DOS_INK(n)
#define v32term_putc        os->putc
#define v32term_puts        os->puts
#define v32term_flush       os->flush
#define v32term_frame       os->frame
#define v32term_goto        os->term_goto
#define v32term_attr        os->term_attr
#define v32term_text        os->term_text
#define v32term_clear()     os->term_fill(0, 0, DOS_ROWS, DOS_COLS, ' ')
#define dos_fopen           os->fopen
#define dos_fgetc           os->fgetc
#define dos_fclose          os->fclose
#define dos_raw_key         os->getkey
#define kbd_connected       os->kbd_connected
#define kbd_update          os->kbd_poll
#define kbd_frame_counter   os->ticks

#include "gfx.h"
#include "snd.h"

/* ---- configuration ------------------------------------------------------ */

#define BAS_MAX_LINES   2048    /* lines in one program */
#define BAS_LINE_MAX    160     /* longest source line */
#define BAS_MAX_TOKS    (BAS_LINE_MAX + 1)  /* tokens lexed from one line: a token is at least a character, so no line is cut off */
#define BAS_MAX_VARS    512     /* variables and arrays in one program */
#define BAS_NAME_MAX    16      /* longest variable name, with suffix */
#define BAS_STACK       64      /* loop / gosub nesting */
#define BAS_STR_POOL    512     /* string literals and names lexed from one line */
#define BAS_CACHE_MAX   262144  /* words of cached tokens for a whole program */
#define BAS_TAB_ZONE    14      /* PRINT ',' column zone width */
#define BAS_MAX_INPUTS  16      /* variables in one INPUT */
#define BAS_MAX_FILES   8       /* file numbers 1 to 8 (V32DOS itself has 8 open files in all) */
#define BAS_FLINE       256     /* longest line LINE INPUT # reads */

/* value types */
#define BT_INT   0
#define BT_FLT   1
#define BT_STR   2

/* token kinds */
#define TK_EOL   0
#define TK_NUM   1
#define TK_STR   2
#define TK_ID    3
#define TK_KW    4
#define TK_OP    5

/* two character operators (single character ones use their own code) */
#define OP_LE    256
#define OP_GE    257
#define OP_NE    258

/* keywords: the codes are indexes into bas_kwnames[] */
#define KW_REM        1
#define KW_PRINT      2
#define KW_INPUT      3
#define KW_IF         4
#define KW_THEN       5
#define KW_ELSEIF     6
#define KW_ELSE       7
#define KW_END        8
#define KW_FOR        9
#define KW_TO         10
#define KW_STEP       11
#define KW_NEXT       12
#define KW_WHILE      13
#define KW_WEND       14
#define KW_DO         15
#define KW_LOOP       16
#define KW_UNTIL      17
#define KW_SELECT     18
#define KW_CASE       19
#define KW_IS         20
#define KW_GOTO       21
#define KW_GOSUB      22
#define KW_RETURN     23
#define KW_DIM        24
#define KW_DEFINT     25
#define KW_DEFSNG     26
#define KW_DEFDBL     27
#define KW_DEFSTR     28
#define KW_RANDOMIZE  29
#define KW_CLS        30
#define KW_LOCATE     31
#define KW_SWAP       32
#define KW_EXIT       33
#define KW_STOP       34
#define KW_LET        35
#define KW_AND        36
#define KW_OR         37
#define KW_NOT        38
#define KW_MOD        39
#define KW_TAB        40
#define KW_SPC        41
#define KW_RND        42
#define KW_INT        43
#define KW_ABS        44
#define KW_SGN        45
#define KW_SIN        46
#define KW_COS        47
#define KW_TAN        48
#define KW_SQR        49
#define KW_ATN        50
#define KW_FIX        51
#define KW_LEN        52
#define KW_LEFTS      53
#define KW_RIGHTS     54
#define KW_MIDS       55
#define KW_CHRS       56
#define KW_ASC        57
#define KW_VAL        58
#define KW_STRS       59
#define KW_UCASES     60
#define KW_LCASES     61
#define KW_SPACES     62
#define KW_STRINGS    63
#define KW_INSTR      64
#define KW_INKEYS     65
#define KW_TIMER      66
#define KW_SCREEN    67
#define KW_COLOR     68
#define KW_PALETTE   69
#define KW_LINE      70
#define KW_CIRCLE    71
#define KW_PAINT     72
#define KW_PSET      73
#define KW_POINT     74
#define KW_GET       75
#define KW_PUT       76
#define KW_PLAY      77
#define KW_SOUND     78
#define KW_BEEP      79
#define KW_LTRIMS     80
#define KW_RTRIMS     81
#define KW_HEXS       82
#define KW_OCTS       83
#define KW_CINT       84
#define KW_CLNG       85
#define KW_SLEEP      86
#define KW_DATA       87
#define KW_READ       88
#define KW_RESTORE    89
#define KW_INPUTS     90
#define KW_CONST      91
#define KW_OPEN       92
#define KW_CLOSE      93
#define KW_WRITE      94
#define KW_EOF        95
#define KW_AS         96
#define KW_VSYNC      97
#define KW_FRAMES     98
#define KW_PAD        99
#define KW_PADPRESSED 100
#define KW_PADHELD    101
#define KW_STICK      102
#define KW_STRIG      103
#define KW_COUNT      103

/* statement block constructs, as seen when scanning lines */
#define BC_OTHER    0
#define BC_IF       1
#define BC_ENDIF    2
#define BC_ELSEIF   3
#define BC_ELSE     4
#define BC_SELECT   5
#define BC_ENDSEL   6
#define BC_CASE     7
#define BC_DO       8
#define BC_LOOP     9
#define BC_WHILE    10
#define BC_WEND     11
#define BC_FOR      12
#define BC_NEXT     13
#define BC_SLIFF    14      /* single line IF: the rest of the line is it */

/* results of a statement */
#define BR_CONT    0        /* done: keep going on this line */
#define BR_LINE    1        /* done with the line: next line */
#define BR_JUMP    2        /* bas_jline/bas_jpos are set */
#define BR_END     3        /* program ended */
#define BR_ERR     (-1)

/* ---- state -------------------------------------------------------------- */

static char *bas_errmsg = NULL;    /* NULL: no error */
static int bas_eline = -1;         /* line the error happened on */

struct bas_val {
    int type;               /* BT_* */
    float f;                /* numeric value (BT_INT keeps it whole) */
    char *s;                /* string value */
    int owned;              /* s is malloc'd and must be freed */
};

struct basic_var;
struct bas_tok {
    int kind;               /* TK_* */
    int ival;               /* keyword or operator code */
    float fval;             /* TK_NUM: the value */
    int isflt;              /* TK_NUM: had a '.' or an exponent */
    char *sval;             /* TK_STR: into bas_pool */
    char *name;             /* TK_ID: upper case, with any suffix; into bas_pool */
    struct basic_var *var;  /* TK_ID: the variable it names, once looked up (bas_tok_var) */
};
/* The tokens of the line being run: bas_toks points either into that line's
 * cache block (bas_lines[n].toks, read only) or at bas_lx_toks. */
static struct bas_tok *bas_toks;
static int bas_ntoks;
/* the lexer's scratch space: every line is lexed here, then copied into a
 * cache block of its own (when that works) */
static struct bas_tok bas_lx_toks[BAS_MAX_TOKS];
static char bas_pool[BAS_STR_POOL];
static int bas_pool_used;
static int bas_cache_words;         /* words held by the line caches */

static char *bas_kwnames[KW_COUNT + 1] = {
    "", "REM", "PRINT", "INPUT", "IF", "THEN", "ELSEIF", "ELSE", "END",
    "FOR", "TO", "STEP", "NEXT", "WHILE", "WEND", "DO", "LOOP", "UNTIL",
    "SELECT", "CASE", "IS", "GOTO", "GOSUB", "RETURN", "DIM", "DEFINT",
    "DEFSNG", "DEFDBL", "DEFSTR", "RANDOMIZE", "CLS", "LOCATE", "SWAP",
    "EXIT", "STOP", "LET", "AND", "OR", "NOT", "MOD", "TAB", "SPC",
    "RND", "INT", "ABS", "SGN", "SIN", "COS", "TAN", "SQR", "ATN",
    "FIX", "LEN", "LEFT$", "RIGHT$", "MID$", "CHR$", "ASC", "VAL",
    "STR$", "UCASE$", "LCASE$", "SPACE$", "STRING$", "INSTR", "INKEY$",
    "TIMER", "SCREEN", "COLOR", "PALETTE", "LINE", "CIRCLE", "PAINT", "PSET", "POINT", "GET", "PUT", "PLAY", "SOUND", "BEEP",
    "LTRIM$", "RTRIM$", "HEX$", "OCT$", "CINT", "CLNG", "SLEEP",
    "DATA", "READ", "RESTORE", "INPUT$", "CONST",
    "OPEN", "CLOSE", "WRITE", "EOF", "AS",
    "VSYNC", "FRAMES", "PAD", "PADPRESSED", "PADHELD", "STICK", "STRIG"
};

/* keywords by first letter: bas_kwhead[c] is the first keyword starting with
 * upper case c (0: none), bas_kwnext[k] the next one with the same letter */
static int bas_kwhead[128];
static int bas_kwnext[KW_COUNT + 1];

static void bas_kw_index(void)
{
    int k, c;

    for (c = 0; c < 128; c++)
        bas_kwhead[c] = 0;
    for (k = KW_COUNT; k >= 1; k--) {       /* backwards: the lists run in table order */
        c = bas_kwnames[k][0];
        bas_kwnext[k] = bas_kwhead[c];
        bas_kwhead[c] = k;
    }
}

/* the program: all line texts live in one malloc'd block */
struct bas_line {
    int num;                /* line number, -1: none */
    char *text;
    struct bas_tok *toks;   /* the cached tokens (NULL: not lexed yet), */
    int ntoks;              /* how many, the final TK_EOL included */
};
static struct bas_line bas_lines[BAS_MAX_LINES];
static int bas_nlines;
static char *bas_text = NULL;

/* variables */
struct basic_var {
    char name[BAS_NAME_MAX];
    int type;               /* BT_* */
    int is_array;
    int is_const;           /* made by CONST: it cannot be assigned to */
    float f;                /* scalar numeric */
    char *s;                /* scalar string, malloc'd */
    int lo, hi;             /* array bounds */
    float *fa;              /* array numeric */
    char **sa;              /* array strings */
};
static struct basic_var bas_vars[BAS_MAX_VARS];
static int bas_nvars;
static int bas_deftype[26];  /* default type per starting letter */

/* the stacks */
struct bas_for {
    struct basic_var *var;
    float limit, step;
    int line, pos;          /* where the loop body starts */
};
static struct bas_for bas_fors[BAS_STACK];
static int bas_nfor;
static int bas_whs[BAS_STACK][2];    /* {line, pos} of each WHILE */
static int bas_nwh;
static int bas_dos[BAS_STACK][2];    /* {line, pos} after each DO */
static int bas_ndo;
static int bas_gos[BAS_STACK][2];    /* {line, pos} to RETURN to */
static int bas_ngos;
static int bas_ifs[BAS_STACK];       /* 1: a branch is running, 0: skipped */
static int bas_nif;
struct bas_sel {
    struct bas_val value;   /* the SELECT CASE expression's value */
    int matched;
};
static struct bas_sel bas_sels[BAS_STACK];
static int bas_nsel;

/* the run */
static int bas_pc;                  /* line index being run */
static int bas_jline, bas_jpos;     /* a BR_JUMP target */
static int bas_frame0;              /* frame counter at program start */
static int bas_seed = 12345;

/* tracked text cursor (v32term's is private), 0 based */
static int bas_col, bas_row;

/* READ: the DATA line it is in (an index into bas_lines) and the offset of the next item in that
 * line's text, or -1 when the line has not been entered yet */
static int bas_dline;
static int bas_dpos = -1;

/* the files OPEN made, by file number */
struct bas_file {
    int used;
    int mode;               /* 1: input, 2: output (or append) */
    int h;                  /* the V32DOS handle */
    int pos, size;          /* input: characters read so far, and in the file */
    int pk;                 /* input: a character read ahead and put back (-2: none) */
    int col;                /* output: the print column (PRINT # zones, TAB) */
    char name[DOS_MAX_PATH + 1];
};
static struct bas_file bas_files[BAS_MAX_FILES + 1];
static int bas_ofile;       /* PRINT # and WRITE # run with this file as the screen (0: the real screen) */

/* INPUT targets */
static struct basic_var *bas_ivars[BAS_MAX_INPUTS];
static int bas_iidx[BAS_MAX_INPUTS];
static int bas_ihasidx[BAS_MAX_INPUTS];

/* ---- errors -------------------------------------------------------------- */

static void bas_error(char *msg)
{
    if (bas_errmsg == NULL) {
        bas_errmsg = msg;
        bas_eline = bas_pc;
    }
}

static void bas_val_init(struct bas_val *v)
{
    v->type = BT_INT;
    v->f = 0;
    v->s = NULL;
    v->owned = 0;
}

static void bas_val_free(struct bas_val *v)
{
    if (v->owned && v->s != NULL)
        free(v->s);
    v->s = NULL;
    v->owned = 0;
}

static int bas_isnum(struct bas_val *v)
{
    return v->type != BT_STR;
}

/* QBasic rounds to nearest on assignment to an integer. */
static int bas_round(float f)
{
    if (f < 0)
        return -(int)(0.5 - f);
    return (int)(f + 0.5);
}

/* QBasic's CINT and CLNG round halves to the even whole number (2.5 is 2, 3.5 is 4).
 * 0 when f does not fit in an int. */
static int bas_round_even(float f, int *n)
{
    int i;
    float d;

    if (f >= 2147483648.0f || f < -2147483648.0f)
        return 0;
    i = (int)f;                         /* truncates: make it the floor */
    if (f < 0 && f != i)
        i--;
    d = f - i;
    if (d > 0.5f || (d == 0.5f && (i & 1)))
        i++;
    *n = i;
    return 1;
}

static char *bas_clone(char *s)
{
    char *p;
    int n;

    n = slen(s);
    p = (char *)malloc(n + 1);
    if (p == NULL) {
        bas_error("Out of memory");
        return NULL;
    }
    scopy(p, s);
    return p;
}

/* ---- text output, with cursor tracking ------------------------------------ */

/* why the last file call of V32DOS failed, in QBasic's words */
static char *bas_ioerr(void)
{
    switch (os->last_error()) {
    case DOS_ERR_NOTFOUND:
        return "File not found";
    case DOS_ERR_PATH:
    case DOS_ERR_NODEV:
    case DOS_ERR_ISDIR:
    case DOS_ERR_NOTDIR:
        return "Path not found";
    case DOS_ERR_DISKFULL:
    case DOS_ERR_DIRFULL:
        return "Disk full";
    case DOS_ERR_RDONLY:
        return "Permission denied";
    case DOS_ERR_ABSENT:
    case DOS_ERR_NOCARD:
    case DOS_ERR_FOREIGN:
        return "Disk not ready";
    case DOS_ERR_OPEN:
        return "Too many files";
    }
    return "Device I/O error";
}

static void bas_outc(int c)
{
    if (bas_ofile > 0) {                /* into a file */
        if (os->fputc(bas_files[bas_ofile].h, c) < 0)
            bas_error(bas_ioerr());
        if (c == '\n')
            bas_col = 0;
        else
            bas_col++;
        return;
    }
    v32term_putc(c);
    if (c == '\n') {
        bas_col = 0;
        if (bas_row < 23)
            bas_row++;
    } else {
        bas_col++;
        if (bas_col >= V32TERM_COLS) {
            bas_col = 0;
            if (bas_row < 23)
                bas_row++;
        }
    }
}

static void bas_outs(char *s)
{
    while (*s != '\0') {
        bas_outc(*s);
        s++;
    }
}

/* a decimal int, with a leading space when asked (as QBasic prints). */
static void bas_itoa(int n, char *out, int space)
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
        tmp[i++] = '0' + n % 10;
        n /= 10;
    }
    if (neg)
        out[j++] = '-';
    else if (space)
        out[j++] = ' ';
    while (i > 0) {
        i--;
        out[j++] = tmp[i];
    }
    out[j] = '\0';
}

/* a float with up to six decimals, trailing zeros trimmed; a whole
 * value prints without the point. `space' as in bas_itoa. */
static void bas_ftoa(float f, char *out, int space)
{
    char tmp[16];
    char frac[8];
    int i = 0, j = 0, neg = 0, ip, d, nd;
    float x;

    if (f < 0) {
        neg = 1;
        f = -f;
    }
    if (neg)
        out[j++] = '-';
    else if (space)
        out[j++] = ' ';
    if (f >= 2000000000.0)
        f = 1999999999.0;
    ip = (int)f;
    x = f - ip;
    if (ip == 0)
        tmp[i++] = '0';
    while (ip > 0) {
        tmp[i++] = '0' + ip % 10;
        ip /= 10;
    }
    while (i > 0) {
        i--;
        out[j++] = tmp[i];
    }
    for (nd = 0; nd < 6; nd++) {
        x = x * 10;
        d = (int)x;
        x = x - d;
        frac[nd] = '0' + d;
    }
    while (nd > 0 && frac[nd - 1] == '0')
        nd--;
    if (nd > 0) {
        out[j++] = '.';
        for (i = 0; i < nd; i++)
            out[j++] = frac[i];
    }
    out[j] = '\0';
}

static void bas_outnum(struct bas_val *v)
{
    char buf[40];

    if (v->type == BT_STR) {
        bas_outs(v->s);
        return;
    }
    if (v->type == BT_INT)
        bas_itoa((int)v->f, buf, 1);
    else
        bas_ftoa(v->f, buf, 1);
    bas_outs(buf);
}

/* parse a decimal number from s, as VAL does (the longest prefix).
 * *end is where parsing stopped. */
static float bas_atof(char *s, char **end)
{
    float v = 0, x;
    int i = 0, neg = 0, en, eneg;

    while (s[i] == ' ' || s[i] == '\t')
        i++;
    if (s[i] == '-') {
        neg = 1;
        i++;
    } else if (s[i] == '+')
        i++;
    while (s[i] >= '0' && s[i] <= '9') {
        v = v * 10 + (s[i] - '0');
        i++;
    }
    if (s[i] == '.') {
        i++;
        x = 0.1f;
        while (s[i] >= '0' && s[i] <= '9') {
            v = v + (s[i] - '0') * x;
            x = x / 10;
            i++;
        }
    }
    if ((s[i] == 'E' || s[i] == 'e') &&
        ((s[i+1] >= '0' && s[i+1] <= '9') ||
         ((s[i+1] == '+' || s[i+1] == '-') &&
          (s[i+2] >= '0' && s[i+2] <= '9')))) {
        i++;
        eneg = 0;
        if (s[i] == '+')
            i++;
        else if (s[i] == '-') {
            eneg = 1;
            i++;
        }
        en = 0;
        while (s[i] >= '0' && s[i] <= '9') {
            en = en * 10 + (s[i] - '0');
            i++;
        }
        while (en > 0) {
            if (eneg)
                v = v / 10;
            else
                v = v * 10;
            en--;
        }
    }
    *end = &s[i];
    if (neg)
        return -v;
    return v;
}

/* ---- the lexer ------------------------------------------------------------- */

/* The end of the line, as opposed to the ELSE of a single line IF, which is
 * also a TK_EOL token (with ival KW_ELSE; the real one has ival 0). */
static int bas_real_eol(int p)
{
    return bas_toks[p].kind == TK_EOL && bas_toks[p].ival == 0;
}

static int bas_stmt_class(int p);

/* In a line with a single line IF, turn the ELSE tokens that belong to it
 * (to it or to an IF nested in its branch) into TK_EOL tokens with ival
 * KW_ELSE. A statement in the branch that is being run then ends at the ELSE
 * as it ends at the end of the line, wherever the statement is reached from
 * (a FOR loop in the branch jumps back into the line, a GOSUB returns into
 * it). bas_st_if finds the ELSE by that mark, and runs the ELSE branch by
 * stepping over it. */
static void bas_mark_else(void)
{
    int q, p, open;

    q = 0;
    for (;;) {
        while (q < bas_ntoks && bas_toks[q].kind == TK_OP && bas_toks[q].ival == ':')
            q++;
        if (q >= bas_ntoks || bas_real_eol(q))
            return;
        if (bas_stmt_class(q) == BC_SLIFF)
            break;
        while (q < bas_ntoks && !bas_real_eol(q) &&
               !(bas_toks[q].kind == TK_OP && bas_toks[q].ival == ':'))
            q++;
    }
    open = 0;
    for (p = q; p < bas_ntoks && !bas_real_eol(p); p++) {
        if (bas_toks[p].kind == TK_KW && bas_toks[p].ival == KW_IF)
            open++;
        else if (bas_toks[p].kind == TK_KW && bas_toks[p].ival == KW_ELSE && open > 0) {
            bas_toks[p].kind = TK_EOL;
            bas_toks[p].ival = KW_ELSE;
            open--;
        }
    }
}

/* A DATA line (DATA is the first statement of a line, and takes the rest of it): the text after the
 * word, else NULL. The lexer and READ both use it, so READ needs no lexing of the lines it passes. */
static char *bas_data_text(char *s)
{
    int c;

    while (*s == ' ' || *s == '\t')
        s++;
    if (upch(s[0]) != 'D' || upch(s[1]) != 'A' || upch(s[2]) != 'T' || upch(s[3]) != 'A')
        return NULL;
    c = upch(s[4]);
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '%' || c == '&' ||
        c == '!' || c == '#' || c == '$')
        return NULL;
    return s + 4;
}

/* Lex text into bas_lx_toks / bas_pool. Returns 1, or 0 when it hit an
 * error (bas_error was called; what was lexed up to there is still in place). */
static int bas_lex_raw(char *text)
{
    char word[BAS_NAME_MAX + 2];
    int i = 0, t = 0, j, k, i0, c, n, isflt, en, eneg, ok = 1;
    float v, x;

    bas_pool_used = 0;
    en = 0;
    if (bas_data_text(text) != NULL) {
        /* DATA: the keyword and the rest of the line as one string, for READ to take apart */
        text = bas_data_text(text);
        en = slen(text);
        if (en + 1 > BAS_STR_POOL) {
            bas_error("Too much text in one line");
            ok = 0;
        } else {
            bas_lx_toks[0].kind = TK_KW;
            bas_lx_toks[0].ival = KW_DATA;
            bas_lx_toks[1].kind = TK_STR;
            bas_lx_toks[1].sval = &bas_pool[0];
            scopy(bas_pool, text);
            bas_pool_used = en + 1;
            t = 2;
        }
        text = "";
    }
    while (t < BAS_MAX_TOKS - 1) {
        c = text[i];
        if (c == '\0')
            break;
        if (c == ' ' || c == '\t') {
            i++;
            continue;
        }
        if (c == '\'')
            break;                          /* comment to end of line */
        if ((c == 'R' || c == 'r') &&
            (text[i+1] == 'E' || text[i+1] == 'e') &&
            (text[i+2] == 'M' || text[i+2] == 'm') &&
            (text[i+3] == '\0' || text[i+3] == ' ' ||
             text[i+3] == '\t' || text[i+3] == '\''))
            break;                          /* REM comment */

        /* string literal */
        if (c == '"') {
            i++;
            j = bas_pool_used;
            while (text[i] != '\0') {
                if (text[i] == '"' && text[i+1] == '"') {
                    bas_pool[j] = '"';
                    j++;
                    i++;
                    i++;
                    continue;
                }
                if (text[i] == '"')
                    break;
                if (j >= BAS_STR_POOL - 2) {
                    bas_error("Too much text in one line");
                    ok = 0;
                    break;
                }
                bas_pool[j] = text[i];
                j++;
                i++;
            }
            if (text[i] != '"') {
                if (bas_errmsg == NULL)
                    bas_error("Unterminated string");
                ok = 0;
                break;
            }
            i++;
            bas_pool[j] = '\0';
            bas_lx_toks[t].kind = TK_STR;
            bas_lx_toks[t].sval = &bas_pool[bas_pool_used];
            bas_pool_used = j + 1;
            t++;
            continue;
        }

        /* number */
        if ((c >= '0' && c <= '9') ||
            (c == '.' && text[i+1] >= '0' && text[i+1] <= '9')) {
            v = 0;
            while (text[i] >= '0' && text[i] <= '9') {
                v = v * 10 + (text[i] - '0');
                i++;
            }
            isflt = 0;
            if (text[i] == '.') {
                isflt = 1;
                i++;
                x = 0.1f;
                while (text[i] >= '0' && text[i] <= '9') {
                    v = v + (text[i] - '0') * x;
                    x = x / 10;
                    i++;
                }
            }
            if ((text[i] == 'E' || text[i] == 'e') &&
                ((text[i+1] >= '0' && text[i+1] <= '9') ||
                 ((text[i+1] == '+' || text[i+1] == '-') &&
                  (text[i+2] >= '0' && text[i+2] <= '9')))) {
                isflt = 1;
                i++;
                eneg = 0;
                if (text[i] == '+')
                    i++;
                else if (text[i] == '-') {
                    eneg = 1;
                    i++;
                }
                en = 0;
                while (text[i] >= '0' && text[i] <= '9') {
                    en = en * 10 + (text[i] - '0');
                    i++;
                }
                while (en > 0) {
                    if (eneg)
                        v = v / 10;
                    else
                        v = v * 10;
                    en--;
                }
            }
            bas_lx_toks[t].kind = TK_NUM;
            bas_lx_toks[t].fval = v;
            bas_lx_toks[t].isflt = isflt;
            t++;
            continue;
        }

        /* word: identifier or keyword */
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            i0 = i;
            j = 0;
            while (((text[i] >= 'A' && text[i] <= 'Z') ||
                    (text[i] >= 'a' && text[i] <= 'z') ||
                    (text[i] >= '0' && text[i] <= '9') ||
                    text[i] == '%' || text[i] == '&' ||
                    text[i] == '!' || text[i] == '#' ||
                    text[i] == '$') && j < BAS_NAME_MAX - 1) {
                word[j] = upch(text[i]);
                j++;
                i++;
            }
            if (((text[i] >= 'A' && text[i] <= 'Z') ||
                 (text[i] >= 'a' && text[i] <= 'z') ||
                 (text[i] >= '0' && text[i] <= '9') ||
                 text[i] == '%' || text[i] == '&' ||
                 text[i] == '!' || text[i] == '#' ||
                 text[i] == '$')) {
                bas_error("Name too long");
                ok = 0;
                break;
            }
            word[j] = '\0';
            n = 0;
            for (j = bas_kwhead[(int)word[0]]; j != 0; j = bas_kwnext[j])
                if (streq(bas_kwnames[j], word)) {
                    n = j;
                    break;
                }
            if (n == 0) {                   /* PRINT#1 and AS#1: a keyword that ends at a '#' */
                for (j = 1; word[j] != '\0' && word[j] != '#'; j++)
                    ;
                if (word[j] == '#') {
                    word[j] = '\0';
                    for (k = bas_kwhead[(int)word[0]]; k != 0; k = bas_kwnext[k])
                        if (streq(bas_kwnames[k], word)) {
                            n = k;
                            i = i0 + j;
                            break;
                        }
                    if (n == 0)
                        word[j] = '#';
                }
            }
            if (n > 0) {
                bas_lx_toks[t].kind = TK_KW;
                bas_lx_toks[t].ival = n;
            } else {
                if (bas_pool_used + slen(word) + 1 > BAS_STR_POOL) {
                    bas_error("Too much text in one line");
                    ok = 0;
                    break;
                }
                bas_lx_toks[t].kind = TK_ID;
                bas_lx_toks[t].var = NULL;
                bas_lx_toks[t].name = &bas_pool[bas_pool_used];
                scopy(bas_lx_toks[t].name, word);
                bas_pool_used = bas_pool_used + slen(word) + 1;
            }
            t++;
            continue;
        }

        /* operators */
        if (c == '<' && text[i+1] == '=') {
            bas_lx_toks[t].kind = TK_OP;
            bas_lx_toks[t].ival = OP_LE;
            t++;
            i++;
            i++;
            continue;
        }
        if (c == '>' && text[i+1] == '=') {
            bas_lx_toks[t].kind = TK_OP;
            bas_lx_toks[t].ival = OP_GE;
            t++;
            i++;
            i++;
            continue;
        }
        if (c == '<' && text[i+1] == '>') {
            bas_lx_toks[t].kind = TK_OP;
            bas_lx_toks[t].ival = OP_NE;
            t++;
            i++;
            i++;
            continue;
        }
        if (c == '?') {
            bas_lx_toks[t].kind = TK_KW;
            bas_lx_toks[t].ival = KW_PRINT;
            t++;
            i++;
            continue;
        }
        if (c == '=' || c == '<' || c == '>' || c == '+' || c == '-' ||
            c == '*' || c == '/' || c == '\\' || c == '^' || c == '(' || c == ')' ||
            c == ',' || c == ';' || c == ':' || c == '#') {
            bas_lx_toks[t].kind = TK_OP;
            bas_lx_toks[t].ival = c;
            t++;
            i++;
            continue;
        }
        bas_error("Unexpected character");
        ok = 0;
        break;
    }
    bas_lx_toks[t].kind = TK_EOL;
    bas_lx_toks[t].ival = 0;
    t++;
    bas_ntoks = t;
    bas_toks = bas_lx_toks;
    bas_mark_else();
    return ok;
}

/* Make line n's tokens the current ones (bas_toks / bas_ntoks). A line is
 * lexed the first time it is reached and its tokens are kept in a block of
 * their own, so the next pass costs nothing. A line that has an error, or
 * that does not fit the cache budget, is just lexed into the scratch space
 * every time, as before. */
static void bas_lex(int n)
{
    struct bas_line *ln = &bas_lines[n];
    struct bas_tok *blk;
    char *pool;
    int i, words, ok;

    if (ln->toks != NULL) {
        bas_toks = ln->toks;
        bas_ntoks = ln->ntoks;
        return;
    }
    ok = bas_lex_raw(ln->text);
    bas_toks = bas_lx_toks;
    if (!ok)
        return;
    words = bas_ntoks * (int)sizeof(struct bas_tok) + bas_pool_used;
    if (bas_cache_words + words > BAS_CACHE_MAX)
        return;
    blk = (struct bas_tok *)malloc(words);
    if (blk == NULL)
        return;
    pool = (char *)(blk + bas_ntoks);
    for (i = 0; i < bas_pool_used; i++)
        pool[i] = bas_pool[i];
    for (i = 0; i < bas_ntoks; i++) {
        blk[i] = bas_lx_toks[i];
        if (blk[i].kind == TK_STR)
            blk[i].sval = pool + (bas_lx_toks[i].sval - bas_pool);
        else if (blk[i].kind == TK_ID)
            blk[i].name = pool + (bas_lx_toks[i].name - bas_pool);
    }
    bas_cache_words += words;
    ln->toks = blk;
    ln->ntoks = bas_ntoks;
    bas_toks = blk;
}

/* ---- variables and arrays -------------------------------------------------- */

static int bas_type_of(char *name)
{
    char c;
    int i;

    i = slen(name) - 1;
    c = name[i];
    if (c == '%' || c == '&')
        return BT_INT;
    if (c == '!' || c == '#')
        return BT_FLT;
    if (c == '$')
        return BT_STR;
    i = name[0] - 'A';
    if (i < 0 || i > 25)
        return BT_FLT;
    return bas_deftype[i];
}

static struct basic_var *bas_var_find(char *name)
{
    int i;

    for (i = 0; i < bas_nvars; i++)
        if (bas_vars[i].name[0] == name[0] && bas_vars[i].name[1] == name[1] &&
            streq(bas_vars[i].name, name))
            return &bas_vars[i];
    return NULL;
}

static struct basic_var *bas_var_get(char *name);

/* The variable named by the TK_ID token p (created when create is set; NULL if
 * it does not exist, or on error). The answer is kept in the token: variables
 * are only ever added, so a name always finds the same entry, and a line that
 * runs many times looks each name up once. */
static struct basic_var *bas_tok_var(int p, int create)
{
    struct basic_var *v;

    v = bas_toks[p].var;
    if (v != NULL)
        return v;
    v = create ? bas_var_get(bas_toks[p].name) : bas_var_find(bas_toks[p].name);
    bas_toks[p].var = v;
    return v;
}

static struct basic_var *bas_var_get(char *name)
{
    struct basic_var *v;

    v = bas_var_find(name);
    if (v != NULL)
        return v;
    if (bas_nvars >= BAS_MAX_VARS) {
        bas_error("Too many variables");
        return NULL;
    }
    v = &bas_vars[bas_nvars];
    bas_nvars++;
    scopy(v->name, name);
    v->type = bas_type_of(name);
    v->is_array = 0;
    v->is_const = 0;
    v->f = 0;
    v->s = NULL;
    v->lo = 0;
    v->hi = 0;
    v->fa = NULL;
    v->sa = NULL;
    return v;
}

/* all Vircon32 types are one word, so counts are word counts */
static int bas_array_make(struct basic_var *v, int lo, int hi)
{
    int i, n;

    if (v->is_array) {
        bas_error("Duplicate definition");
        return 0;
    }
    if (hi < lo) {
        bas_error("Bad subscript range");
        return 0;
    }
    n = hi - lo + 1;
    if (v->type == BT_STR) {
        v->sa = (char **)malloc(n);
        if (v->sa == NULL) {
            bas_error("Out of memory");
            return 0;
        }
        for (i = 0; i < n; i++)
            v->sa[i] = NULL;
    } else {
        v->fa = (float *)malloc(n);
        if (v->fa == NULL) {
            bas_error("Out of memory");
            return 0;
        }
        for (i = 0; i < n; i++)
            v->fa[i] = 0;
    }
    v->is_array = 1;
    v->lo = lo;
    v->hi = hi;
    return 1;
}

static int bas_idx(struct basic_var *v, int i)
{
    if (!v->is_array) {
        bas_error("Not an array");
        return -1;
    }
    if (i < v->lo || i > v->hi) {
        bas_error("Subscript out of range");
        return -1;
    }
    return i - v->lo;
}

/* read a scalar or an array element into out (strings are aliased) */
static void bas_read(struct basic_var *v, int hasidx, int idx,
                     struct bas_val *out)
{
    int p;

    bas_val_init(out);
    if (v->type == BT_STR) {
        out->type = BT_STR;
        if (hasidx) {
            p = bas_idx(v, idx);
            if (p < 0)
                return;
            out->s = v->sa[p];
        } else
            out->s = v->s;
        if (out->s == NULL)
            out->s = "";
        out->owned = 0;
        return;
    }
    out->type = v->type;
    if (hasidx) {
        p = bas_idx(v, idx);
        if (p < 0)
            return;
        out->f = v->fa[p];
    } else
        out->f = v->f;
}

static void bas_assign(struct basic_var *v, int hasidx, int idx,
                       struct bas_val *val)
{
    float f;
    char *nu, **tgt;
    int p;

    if (val->type == BT_STR) {
        if (v->type != BT_STR) {
            bas_error("Type mismatch");
            return;
        }
        if (hasidx) {
            p = bas_idx(v, idx);
            if (p < 0)
                return;
            tgt = &v->sa[p];
        } else
            tgt = &v->s;
        if (val->owned) {
            free(*tgt);
            *tgt = val->s;
            val->s = NULL;
            val->owned = 0;
        } else {
            nu = bas_clone(val->s);        /* clone before free: A$ = A$ */
            if (nu == NULL)
                return;
            free(*tgt);
            *tgt = nu;
        }
        return;
    }
    if (v->type == BT_STR) {
        bas_error("Type mismatch");
        return;
    }
    f = val->f;
    if (v->type == BT_INT)
        f = bas_round(f);
    if (hasidx) {
        p = bas_idx(v, idx);
        if (p < 0)
            return;
        v->fa[p] = f;
    } else
        v->f = f;
}

/* ---- expressions ------------------------------------------------------------ */

static void bas_expr(int *tp, struct bas_val *out);
static void bas_expr_or(int *tp, struct bas_val *out);
static void bas_expr_and(int *tp, struct bas_val *out);
static void bas_expr_not(int *tp, struct bas_val *out);
static void bas_expr_rel(int *tp, struct bas_val *out);
static void bas_expr_add(int *tp, struct bas_val *out);
static void bas_expr_mul(int *tp, struct bas_val *out);
static void bas_expr_unary(int *tp, struct bas_val *out);
static void bas_expr_pow(int *tp, struct bas_val *out);
static void bas_expr_atom(int *tp, struct bas_val *out);
static void bas_gpointfn(int *tp, struct bas_val *out);   /* basgfx.c */
static int bas_filenum(int *tp, int *n);
static struct bas_file *bas_getfile(int n, int mode);
static int bas_fgetc(struct bas_file *f);
static int bas_feof(struct bas_file *f);

/* a macro: it is tested all over the parser, and a call costs more than the test.
 * (p and op are evaluated more than once: no side effects in them) */
#define bas_tok_isop(p, op) \
    ((p) < bas_ntoks && bas_toks[(p)].kind == TK_OP && bas_toks[(p)].ival == (op))

static int bas_expect(int *tp, int op)
{
    if (!bas_tok_isop(*tp, op)) {
        bas_error("Syntax error");
        return 0;
    }
    (*tp)++;
    return 1;
}

static void bas_expr(int *tp, struct bas_val *out)
{
    bas_val_init(out);
    if (bas_errmsg)
        return;
    bas_expr_or(tp, out);
}

static void bas_expr_or(int *tp, struct bas_val *out)
{
    struct bas_val rhs;

    bas_expr_and(tp, out);
    while (!bas_errmsg && *tp < bas_ntoks &&
           bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_OR) {
        (*tp)++;
        bas_val_init(&rhs);
        bas_expr_and(tp, &rhs);
        if (bas_isnum(out) && bas_isnum(&rhs))
            out->f = (int)out->f | (int)rhs.f;
        else {
            bas_error("Type mismatch");
            bas_val_free(&rhs);
        }
    }
}

static void bas_expr_and(int *tp, struct bas_val *out)
{
    struct bas_val rhs;

    bas_expr_not(tp, out);
    while (!bas_errmsg && *tp < bas_ntoks &&
           bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_AND) {
        (*tp)++;
        bas_val_init(&rhs);
        bas_expr_not(tp, &rhs);
        if (bas_isnum(out) && bas_isnum(&rhs))
            out->f = (int)out->f & (int)rhs.f;
        else {
            bas_error("Type mismatch");
            bas_val_free(&rhs);
        }
    }
}

static void bas_expr_not(int *tp, struct bas_val *out)
{
    int n = 0, i;

    while (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
           bas_toks[*tp].ival == KW_NOT) {
        n++;
        (*tp)++;
    }
    bas_expr_rel(tp, out);
    if (bas_errmsg)
        return;
    if (n > 0) {
        /* only a real NOT demands a number: a plain string must ride
         * through untouched, or PRINT "..." could never work */
        if (!bas_isnum(out)) {
            bas_error("Type mismatch");
            return;
        }
        for (i = 0; i < n; i++)
            out->f = -1 - (int)out->f;    /* NOT, bitwise: -1 - x */
        out->type = BT_INT;
    }
}

static int bas_scmp(char *a, char *b)
{
    int i;

    for (i = 0; a[i] != '\0' && b[i] != '\0'; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    if (a[i] == b[i])
        return 0;
    if (a[i] == '\0')
        return -1;
    return 1;
}

/* the six relations; the result is QBasic's -1 (true) or 0 */
static void bas_relation(struct bas_val *a, struct bas_val *b, int op,
                         struct bas_val *out)
{
    int r = 0, ok = 0;

    if (a->type == BT_STR && b->type == BT_STR) {
        r = bas_scmp(a->s, b->s);
        ok = 1;
    } else if (bas_isnum(a) && bas_isnum(b)) {
        if (a->f < b->f)
            r = -1;
        else if (a->f > b->f)
            r = 1;
        else
            r = 0;
        ok = 1;
    }
    if (ok) {
        if (op == '=')
            r = (r == 0);
        else if (op == OP_NE)
            r = (r != 0);
        else if (op == '<')
            r = (r < 0);
        else if (op == '>')
            r = (r > 0);
        else if (op == OP_LE)
            r = (r <= 0);
        else
            r = (r >= 0);
        if (r)
            r = -1;
    } else
        bas_error("Type mismatch");
    bas_val_free(a);
    bas_val_free(b);
    bas_val_init(out);
    out->type = BT_INT;
    out->f = r;
}

static void bas_expr_rel(int *tp, struct bas_val *out)
{
    struct bas_val rhs;
    int op;

    bas_expr_add(tp, out);
    while (!bas_errmsg && *tp < bas_ntoks &&
           bas_toks[*tp].kind == TK_OP &&
           (bas_toks[*tp].ival == '=' || bas_toks[*tp].ival == '<' ||
            bas_toks[*tp].ival == '>' || bas_toks[*tp].ival == OP_LE ||
            bas_toks[*tp].ival == OP_GE || bas_toks[*tp].ival == OP_NE)) {
        op = bas_toks[*tp].ival;
        (*tp)++;
        bas_val_init(&rhs);
        bas_expr_add(tp, &rhs);
        bas_relation(out, &rhs, op, out);
    }
}

static void bas_expr_add(int *tp, struct bas_val *out)
{
    struct bas_val rhs;
    int op;
    char *nu;
    int la, lb;

    bas_expr_mul(tp, out);
    while (!bas_errmsg && *tp < bas_ntoks && bas_toks[*tp].kind == TK_OP &&
           (bas_toks[*tp].ival == '+' || bas_toks[*tp].ival == '-')) {
        op = bas_toks[*tp].ival;
        (*tp)++;
        bas_val_init(&rhs);
        bas_expr_mul(tp, &rhs);
        if (bas_errmsg)
            return;
        if (op == '+' &&
            (out->type == BT_STR || rhs.type == BT_STR)) {
            if (out->type != BT_STR || rhs.type != BT_STR) {
                bas_error("Type mismatch");
                bas_val_free(&rhs);
                return;
            }
            la = slen(out->s);
            lb = slen(rhs.s);
            nu = (char *)malloc(la + lb + 1);
            if (nu == NULL) {
                bas_error("Out of memory");
                bas_val_free(&rhs);
                return;
            }
            scopy(nu, out->s);
            scopy(nu + la, rhs.s);
            bas_val_free(out);
            bas_val_free(&rhs);
            bas_val_init(out);
            out->type = BT_STR;
            out->s = nu;
            out->owned = 1;
        } else if (!bas_isnum(out) || !bas_isnum(&rhs)) {
            bas_error("Type mismatch");
            bas_val_free(&rhs);
            return;
        } else {
            out->f = (op == '+') ? out->f + rhs.f : out->f - rhs.f;
            out->type = (out->type == BT_INT && rhs.type == BT_INT) ?
                        BT_INT : BT_FLT;
        }
    }
}

static void bas_expr_mul(int *tp, struct bas_val *out)
{
    struct bas_val rhs;
    int op, xi, yi;

    bas_expr_unary(tp, out);
    while (!bas_errmsg && *tp < bas_ntoks &&
           ((bas_toks[*tp].kind == TK_OP &&
             (bas_toks[*tp].ival == '*' || bas_toks[*tp].ival == '/' ||
              bas_toks[*tp].ival == '\\')) ||
            (bas_toks[*tp].kind == TK_KW &&
             bas_toks[*tp].ival == KW_MOD))) {
        op = bas_toks[*tp].ival;
        (*tp)++;
        bas_val_init(&rhs);
        bas_expr_unary(tp, &rhs);
        if (bas_errmsg)
            return;
        if (!bas_isnum(out) || !bas_isnum(&rhs)) {
            bas_error("Type mismatch");
            return;
        }
        if (op == '*') {
            out->f = out->f * rhs.f;
            out->type = (out->type == BT_INT && rhs.type == BT_INT) ?
                        BT_INT : BT_FLT;
        } else if (op == '/') {
            if (rhs.f == 0) {
                bas_error("Division by zero");
                return;
            }
            out->f = out->f / rhs.f;
            out->type = BT_FLT;
        } else {
            xi = (int)out->f;
            yi = (int)rhs.f;
            if (yi == 0) {
                bas_error("Division by zero");
                return;
            }
            if (op == '\\')
                out->f = xi / yi;
            else
                out->f = xi - (xi / yi) * yi;
            out->type = BT_INT;
        }
    }
}

/* -2^2 is -(2^2), as in BASIC: the unary minus applies after */
static void bas_expr_unary(int *tp, struct bas_val *out)
{
    int neg = 0;

    while (bas_tok_isop(*tp, '-')) {
        neg = !neg;
        (*tp)++;
    }
    while (bas_tok_isop(*tp, '+'))
        (*tp)++;
    bas_expr_pow(tp, out);
    if (bas_errmsg)
        return;
    if (neg) {
        if (!bas_isnum(out)) {
            bas_error("Type mismatch");
            return;
        }
        out->f = -out->f;
    }
}

static void bas_expr_pow(int *tp, struct bas_val *out)
{
    struct bas_val rhs;
    float r, base;
    int n, neg, bothint;

    bas_expr_atom(tp, out);
    while (!bas_errmsg && bas_tok_isop(*tp, '^')) {
        (*tp)++;
        bas_val_init(&rhs);
        bas_expr_unary(tp, &rhs);
        if (bas_errmsg)
            return;
        if (!bas_isnum(out) || !bas_isnum(&rhs)) {
            bas_error("Type mismatch");
            return;
        }
        n = (int)rhs.f;
        if (rhs.f != n) {
            bas_error("Bad exponent");
            return;
        }
        base = out->f;
        neg = 0;
        if (n < 0) {
            if (base == 0) {
                bas_error("Division by zero");
                return;
            }
            neg = 1;
            n = -n;
        }
        r = 1;
        while (n > 0) {
            r = r * base;
            n--;
        }
        if (neg)
            r = 1 / r;
        bothint = (out->type == BT_INT && rhs.type == BT_INT && !neg);
        out->f = r;
        out->type = bothint ? BT_INT : BT_FLT;
    }
}

/* the next key press, as INKEY$ ("" when nothing is waiting) */
static void bas_inkey(struct bas_val *out)
{
    static char buf[3];
    int code;

    bas_val_init(out);
    out->type = BT_STR;
    out->s = "";
    if (!kbd_connected())
        return;                       /* the OSK cannot be polled */
    v32term_frame();
    for (;;) {
        code = os->keyhit();          /* releases and shift keys are not typed: it skips them */
        if (code < 0)
            return;
        if (code >= 32 && code <= 126) {
            buf[0] = code;
            buf[1] = '\0';
            out->s = buf;
            return;
        }
        if (code == 13 || code == 27 || code == 8 || code == 9) {
            buf[0] = code;
            buf[1] = '\0';
            out->s = buf;
            return;
        }
        if (code >= 1 && code <= 4) {
            /* the arrows: one control character each (QBasic's
             * CHR$(0)+code cannot be a string here, it would end at the NUL) */
            buf[0] = code == 1 ? 30 : code == 2 ? 31 :
                     code == 3 ? 29 : 28;
            buf[1] = '\0';
            out->s = buf;
            return;
        }
        /* other special keys are not reported */
    }
}

/* one string argument, in a1 */
static int bas_strarg(int *tp, struct bas_val *a1)
{
    bas_val_init(a1);
    if (!bas_expect(tp, '('))
        return 0;
    bas_expr(tp, a1);
    if (bas_errmsg)
        return 0;
    if (!bas_expect(tp, ')'))
        return 0;
    if (a1->type != BT_STR) {
        bas_error("Type mismatch");
        return 0;
    }
    return 1;
}

/* one numeric argument, in a1 */
static int bas_numarg(int *tp, struct bas_val *a1)
{
    bas_val_init(a1);
    if (!bas_expect(tp, '('))
        return 0;
    bas_expr(tp, a1);
    if (bas_errmsg)
        return 0;
    if (!bas_expect(tp, ')'))
        return 0;
    if (!bas_isnum(a1)) {
        bas_error("Type mismatch");
        return 0;
    }
    return 1;
}

/* ---- the gamepads (DOSAPI 20: os->pad_frames) ---------------------------------------
 *
 *   PAD(button[, port])         -1 while the button is down, else 0          (v32basic's names and numbers:
 *   PADPRESSED(button[, port])  -1 only on the frame it went down             0 left 1 right 2 up 3 down 4 A 5 B
 *   PADHELD(button[, port])     frames it has been down, 0 while up           6 X 7 Y 8 L 9 R 10 START; port 0-3)
 *   STICK(n)                    QBasic's joystick: n 0/1 x/y of pad 0, 2/3 of pad 1: 1, 100 or 200
 *   STRIG(n)                    QBasic's triggers: n 0 A of pad 0 pressed since the last STRIG(0), 1 A down now;
 *                               2/3 the same for pad 1; 4/5 B of pad 0; 6/7 B of pad 1
 * The v32kbd keyboard's port reads as the keyboard (arrows or WASD, Space = A, X = B, Enter = START: src/game.c). */
static int bas_strig_at[8];             /* frame of the last STRIG(n), per n */

static void bas_padfn(int k, int *tp, struct bas_val *out)
{
    struct bas_val a, b;
    int n, port = 0, f, x, now;

    bas_val_init(&a);
    if (!bas_expect(tp, '('))
        return;
    bas_expr(tp, &a);
    if (bas_errmsg)
        return;
    if (!bas_isnum(&a)) {
        bas_error("Type mismatch");
        return;
    }
    n = (int)a.f;
    if ((k == KW_PAD || k == KW_PADPRESSED || k == KW_PADHELD) && bas_tok_isop(*tp, ',')) {
        (*tp)++;
        bas_val_init(&b);
        bas_expr(tp, &b);
        if (bas_errmsg)
            return;
        if (!bas_isnum(&b)) {
            bas_error("Type mismatch");
            return;
        }
        port = (int)b.f;
    }
    if (!bas_expect(tp, ')'))
        return;
    if (os->version < 20) {
        bas_error("Needs a newer V32DOS");
        return;
    }
    out->type = BT_INT;
    if (k == KW_STICK) {
        if (n < 0 || n > 3) {
            bas_error("Illegal function call");
            return;
        }
        port = n / 2;
        if (n % 2 == 0)
            x = (os->pad_frames(port, 1) > 0) - (os->pad_frames(port, 0) > 0);   /* right - left */
        else
            x = (os->pad_frames(port, 3) > 0) - (os->pad_frames(port, 2) > 0);   /* down - up */
        out->f = x < 0 ? 1 : x > 0 ? 200 : 100;
        return;
    }
    if (k == KW_STRIG) {
        if (n < 0 || n > 7) {
            bas_error("Illegal function call");
            return;
        }
        port = (n / 2) % 2;
        f = os->pad_frames(port, n < 4 ? 4 : 5);
        if (n % 2 == 1) {
            out->f = f > 0 ? -1 : 0;
            return;
        }
        now = os->ticks();              /* pressed since the last STRIG(n): it went down after that call */
        out->f = f > 0 && (bas_strig_at[n] == 0 || f <= now - bas_strig_at[n]) ? -1 : 0;
        bas_strig_at[n] = now;
        return;
    }
    if (n < 0 || n > 10 || port < 0 || port > 3) {
        bas_error("Illegal function call");
        return;
    }
    f = os->pad_frames(port, n);
    if (k == KW_PAD)
        out->f = f > 0 ? -1 : 0;
    else if (k == KW_PADPRESSED)
        out->f = f == 1 ? -1 : 0;
    else
        out->f = f;
}

/* out is a new string of the first n characters of src */
static int bas_retstr(struct bas_val *out, char *src, int n)
{
    char *nu;
    int i;

    nu = (char *)malloc(n + 1);
    if (nu == NULL) {
        bas_error("Out of memory");
        return 0;
    }
    for (i = 0; i < n; i++)
        nu[i] = src[i];
    nu[n] = '\0';
    out->type = BT_STR;
    out->s = nu;
    out->owned = 1;
    return 1;
}

static void bas_expr_atom(int *tp, struct bas_val *out)
{
    struct basic_var *v;
    struct bas_val iv, a1, a2;
    char *s1, *nu;
    int p, k, n, i, start, len;
    char buf[40], *end;

    bas_val_init(out);
    if (bas_errmsg)
        return;
    if (*tp >= bas_ntoks) {
        bas_error("Syntax error");
        return;
    }
    p = *tp;

    if (bas_toks[p].kind == TK_NUM) {
        out->type = bas_toks[p].isflt ? BT_FLT : BT_INT;
        out->f = bas_toks[p].fval;
        *tp = p + 1;
        return;
    }
    if (bas_toks[p].kind == TK_STR) {
        out->type = BT_STR;
        out->s = bas_toks[p].sval;
        out->owned = 0;
        *tp = p + 1;
        return;
    }
    if (bas_tok_isop(p, '(')) {
        p++;
        bas_expr(&p, out);
        if (bas_errmsg)
            return;
        if (!bas_expect(&p, ')')) {
            bas_val_free(out);
            bas_val_init(out);
            return;
        }
        *tp = p;
        return;
    }
    if (bas_toks[p].kind == TK_ID) {
        v = bas_tok_var(p, 1);
        if (v == NULL)
            return;
        p++;
        if (bas_tok_isop(p, '(')) {
            p++;
            bas_val_init(&iv);
            bas_expr(&p, &iv);
            if (bas_errmsg)
                return;
            if (!bas_isnum(&iv)) {
                bas_error("Type mismatch");
                return;
            }
            if (bas_tok_isop(p, ',')) {
                bas_error("Only one dimension for now");
                return;
            }
            if (!bas_expect(&p, ')'))
                return;
            if (!v->is_array) {
                if (!bas_array_make(v, 0, 10))
                    return;
            }
            bas_read(v, 1, (int)iv.f, out);
        } else
            bas_read(v, 0, 0, out);
        *tp = p;
        return;
    }
    if (bas_toks[p].kind != TK_KW) {
        bas_error("Syntax error");
        return;
    }

    /* a function */
    k = bas_toks[p].ival;
    p++;

    if (k == KW_POINT) {
        bas_gpointfn(&p, out);
        if (!bas_errmsg)
            *tp = p;
        return;
    }
    if (k == KW_PAD || k == KW_PADPRESSED || k == KW_PADHELD || k == KW_STICK || k == KW_STRIG) {
        bas_padfn(k, &p, out);
        if (!bas_errmsg)
            *tp = p;
        return;
    }
    if (k == KW_RND || k == KW_TIMER || k == KW_INKEYS || k == KW_FRAMES) {
        if (bas_tok_isop(p, '(')) {
            p++;
            if (k == KW_RND && !bas_tok_isop(p, ')')) {
                bas_val_init(&a1);
                bas_expr(&p, &a1);      /* RND(n): the argument is ignored */
                if (bas_errmsg)
                    return;
                if (!bas_isnum(&a1)) {
                    bas_error("Type mismatch");
                    return;
                }
            }
            if (!bas_expect(&p, ')'))
                return;
        }
        if (k == KW_RND) {
            bas_seed = bas_seed * 1103515245 + 12345;
            out->type = BT_FLT;
            out->f = ((bas_seed >> 16) & 0x7FFF) / 32768.0;
        } else if (k == KW_TIMER) {
            out->type = BT_FLT;
            out->f = (kbd_frame_counter() - bas_frame0) / 60.0;
        } else if (k == KW_FRAMES) {
            out->type = BT_INT;             /* frames since power on, 60 a second (v32basic's FRAMES) */
            out->f = os->ticks();
        } else
            bas_inkey(out);
        *tp = p;
        return;
    }

    if (k == KW_INT || k == KW_FIX || k == KW_ABS || k == KW_SGN ||
        k == KW_SIN || k == KW_COS || k == KW_TAN || k == KW_SQR ||
        k == KW_ATN) {
        if (!bas_numarg(&p, &a1))
            return;
        n = 0;
        if (k == KW_INT) {
            n = (int)a1.f;
            if (a1.f < 0 && a1.f != n)
                n--;
            out->type = BT_INT;
            out->f = n;
        } else if (k == KW_FIX) {
            out->type = BT_INT;
            out->f = (int)a1.f;
        } else if (k == KW_ABS) {
            out->type = a1.type;
            out->f = a1.f < 0 ? -a1.f : a1.f;
        } else if (k == KW_SGN) {
            out->type = BT_INT;
            out->f = a1.f < 0 ? -1 : (a1.f > 0 ? 1 : 0);
        } else if (k == KW_SIN) {
            out->type = BT_FLT;
            out->f = sin(a1.f);
        } else if (k == KW_COS) {
            out->type = BT_FLT;
            out->f = cos(a1.f);
        } else if (k == KW_TAN) {
            out->type = BT_FLT;
            out->f = tan(a1.f);
        } else if (k == KW_SQR) {
            if (a1.f < 0) {
                bas_error("Illegal function call");
                return;
            }
            out->type = BT_FLT;
            out->f = sqrt(a1.f);
        } else {                        /* KW_ATN */
            out->type = BT_FLT;
            out->f = atan2(a1.f, 1.0);
        }
        *tp = p;
        return;
    }

    if (k == KW_LEN || k == KW_ASC || k == KW_VAL ||
        k == KW_UCASES || k == KW_LCASES || k == KW_STRS ||
        k == KW_CHRS || k == KW_SPACES) {
        if (k == KW_STRS) {
            if (!bas_numarg(&p, &a1))
                return;
            if (a1.type == BT_INT)
                bas_itoa((int)a1.f, buf, 1);
            else
                bas_ftoa(a1.f, buf, 1);
            nu = bas_clone(buf);
            if (nu == NULL)
                return;
            out->type = BT_STR;
            out->s = nu;
            out->owned = 1;
        } else if (k == KW_CHRS) {
            if (!bas_numarg(&p, &a1))
                return;
            n = (int)a1.f;
            if (n < 0 || n > 255) {
                bas_error("Illegal function call");
                return;
            }
            nu = (char *)malloc(2);
            if (nu == NULL) {
                bas_error("Out of memory");
                return;
            }
            nu[0] = n;
            nu[1] = '\0';
            out->type = BT_STR;
            out->s = nu;
            out->owned = 1;
        } else if (k == KW_SPACES) {
            if (!bas_numarg(&p, &a1))
                return;
            n = (int)a1.f;
            if (n < 0 || n > 1024) {
                bas_error("Illegal function call");
                return;
            }
            nu = (char *)malloc(n + 1);
            if (nu == NULL) {
                bas_error("Out of memory");
                return;
            }
            for (i = 0; i < n; i++)
                nu[i] = ' ';
            nu[n] = '\0';
            out->type = BT_STR;
            out->s = nu;
            out->owned = 1;
        } else {
            if (!bas_strarg(&p, &a1))
                return;
            if (k == KW_LEN) {
                out->type = BT_INT;
                out->f = slen(a1.s);
            } else if (k == KW_ASC) {
                if (a1.s[0] == '\0') {
                    bas_error("Illegal function call");
                    bas_val_free(&a1);
                    return;
                }
                out->type = BT_INT;
                out->f = a1.s[0];
            } else if (k == KW_VAL) {
                out->type = BT_FLT;
                out->f = bas_atof(a1.s, &end);
            } else {                    /* UCASE$ / LCASE$ */
                nu = bas_clone(a1.s);
                if (nu == NULL) {
                    bas_val_free(&a1);
                    return;
                }
                if (k == KW_UCASES) {
                    for (i = 0; nu[i] != '\0'; i++)
                        if (nu[i] >= 'a' && nu[i] <= 'z')
                            nu[i] = nu[i] - 32;
                } else {
                    for (i = 0; nu[i] != '\0'; i++)
                        if (nu[i] >= 'A' && nu[i] <= 'Z')
                            nu[i] = nu[i] + 32;
                }
                out->type = BT_STR;
                out->s = nu;
                out->owned = 1;
            }
            bas_val_free(&a1);
        }
        *tp = p;
        return;
    }

    if (k == KW_LTRIMS || k == KW_RTRIMS) {
        if (!bas_strarg(&p, &a1))
            return;
        start = 0;
        n = slen(a1.s);
        if (k == KW_LTRIMS) {
            while (a1.s[start] == ' ')
                start++;
        } else {
            while (n > 0 && a1.s[n - 1] == ' ')
                n--;
        }
        if (bas_retstr(out, a1.s + start, n - start))
            *tp = p;
        bas_val_free(&a1);
        return;
    }

    if (k == KW_HEXS || k == KW_OCTS) {
        /* the number is rounded; a negative one shows its two's complement: 16 bits down to -32768
         * (HEX$(-1) is FFFF), else 32 */
        if (!bas_numarg(&p, &a1))
            return;
        if (!bas_round_even(a1.f, &n)) {
            bas_error("Overflow");
            return;
        }
        if (n < 0 && n >= -32768)
            n = n & 65535;
        len = 0;
        if (k == KW_HEXS) {
            for (i = 7; i >= 0; i--) {
                start = (n >> (4 * i)) & 15;
                if (start != 0 || len > 0 || i == 0) {
                    buf[len] = start < 10 ? '0' + start : 'A' + start - 10;
                    len++;
                }
            }
        } else {
            for (i = 10; i >= 0; i--) {
                start = (n >> (3 * i)) & (i == 10 ? 3 : 7);
                if (start != 0 || len > 0 || i == 0) {
                    buf[len] = '0' + start;
                    len++;
                }
            }
        }
        if (bas_retstr(out, buf, len))
            *tp = p;
        return;
    }

    if (k == KW_EOF) {
        if (!bas_expect(&p, '(') || !bas_filenum(&p, &n) || !bas_expect(&p, ')'))
            return;
        if (bas_getfile(n, 1) == NULL)
            return;
        out->type = BT_INT;
        out->f = bas_feof(&bas_files[n]) ? -1 : 0;
        *tp = p;
        return;
    }

    if (k == KW_INPUTS) {
        /* INPUT$(n[, [#]f]): n characters of a file, or n keys, not echoed (the arrows come as INKEY$
         * gives them; Ctrl-C and the left arrow are the same code from the keyboard, so Ctrl-C does not stop it) */
        if (!bas_expect(&p, '('))
            return;
        bas_val_init(&a1);
        bas_expr(&p, &a1);
        if (bas_errmsg)
            return;
        if (!bas_isnum(&a1)) {
            bas_error("Type mismatch");
            return;
        }
        n = (int)a1.f;
        start = 0;
        if (bas_tok_isop(p, ',')) {
            p++;
            if (!bas_filenum(&p, &start) || bas_getfile(start, 1) == NULL)
                return;
        }
        if (!bas_expect(&p, ')'))
            return;
        if (n < 1 || n > 255) {
            bas_error("Illegal function call");
            return;
        }
        nu = (char *)malloc(n + 1);
        if (nu == NULL) {
            bas_error("Out of memory");
            return;
        }
        v32term_flush();
        for (len = 0; len < n;) {
            if (start > 0) {
                i = bas_fgetc(&bas_files[start]);
                if (i < 0) {
                    bas_error("Input past end of file");
                    free(nu);
                    return;
                }
                nu[len] = i;
                len++;
                continue;
            }
            i = dos_raw_key();
            if (i >= 1 && i <= 4)
                i = i == 1 ? 30 : i == 2 ? 31 : i == 3 ? 29 : 28;
            else if (!((i >= 32 && i <= 126) || i == 13 || i == 27 || i == 8 || i == 9))
                continue;
            nu[len] = i;
            len++;
        }
        nu[n] = '\0';
        out->type = BT_STR;
        out->s = nu;
        out->owned = 1;
        *tp = p;
        return;
    }

    if (k == KW_CINT || k == KW_CLNG) {
        if (!bas_numarg(&p, &a1))
            return;
        if (!bas_round_even(a1.f, &n) || (k == KW_CINT && (n < -32768 || n > 32767))) {
            bas_error("Overflow");
            return;
        }
        out->type = BT_INT;
        out->f = n;
        *tp = p;
        return;
    }

    if (k == KW_LEFTS || k == KW_RIGHTS) {
        if (!bas_expect(&p, '('))
            return;
        bas_val_init(&a1);
        bas_expr(&p, &a1);
        if (bas_errmsg)
            return;
        if (a1.type != BT_STR) {
            bas_error("Type mismatch");
            return;
        }
        if (!bas_expect(&p, ',')) {
            bas_val_free(&a1);
            return;
        }
        bas_val_init(&a2);
        bas_expr(&p, &a2);
        if (bas_errmsg) {
            bas_val_free(&a1);
            return;
        }
        if (!bas_expect(&p, ')')) {
            bas_val_free(&a1);
            bas_val_free(&a2);
            return;
        }
        if (!bas_isnum(&a2)) {
            bas_error("Type mismatch");
            bas_val_free(&a1);
            return;
        }
        n = (int)a2.f;
        if (n < 0) {
            bas_error("Illegal function call");
            bas_val_free(&a1);
            return;
        }
        i = slen(a1.s);
        if (n > i)
            n = i;
        nu = (char *)malloc(n + 1);
        if (nu == NULL) {
            bas_error("Out of memory");
            bas_val_free(&a1);
            return;
        }
        if (k == KW_LEFTS) {
            for (i = 0; i < n; i++)
                nu[i] = a1.s[i];
        } else {
            start = slen(a1.s) - n;
            for (i = 0; i < n; i++)
                nu[i] = a1.s[start + i];
        }
        nu[n] = '\0';
        bas_val_free(&a1);
        out->type = BT_STR;
        out->s = nu;
        out->owned = 1;
        *tp = p;
        return;
    }

    if (k == KW_MIDS) {
        if (!bas_expect(&p, '('))
            return;
        bas_val_init(&a1);
        bas_expr(&p, &a1);
        if (bas_errmsg)
            return;
        if (a1.type != BT_STR) {
            bas_error("Type mismatch");
            return;
        }
        if (!bas_expect(&p, ',')) {
            bas_val_free(&a1);
            return;
        }
        bas_val_init(&a2);
        bas_expr(&p, &a2);
        if (bas_errmsg) {
            bas_val_free(&a1);
            return;
        }
        if (!bas_isnum(&a2)) {
            bas_error("Type mismatch");
            bas_val_free(&a1);
            return;
        }
        start = (int)a2.f;
        if (bas_tok_isop(p, ',')) {
            p++;
            bas_val_init(&a2);
            bas_expr(&p, &a2);
            if (bas_errmsg) {
                bas_val_free(&a1);
                return;
            }
            if (!bas_isnum(&a2)) {
                bas_error("Type mismatch");
                bas_val_free(&a1);
                return;
            }
            len = (int)a2.f;
        } else
            len = 32000;
        if (!bas_expect(&p, ')')) {
            bas_val_free(&a1);
            return;
        }
        if (start < 1 || len < 0) {
            bas_error("Illegal function call");
            bas_val_free(&a1);
            return;
        }
        i = slen(a1.s);
        if (start > i)
            start = i + 1;
        n = i - start + 1;
        if (n > len)
            n = len;
        nu = (char *)malloc(n + 1);
        if (nu == NULL) {
            bas_error("Out of memory");
            bas_val_free(&a1);
            return;
        }
        for (i = 0; i < n; i++)
            nu[i] = a1.s[start - 1 + i];
        nu[n] = '\0';
        bas_val_free(&a1);
        out->type = BT_STR;
        out->s = nu;
        out->owned = 1;
        *tp = p;
        return;
    }

    if (k == KW_STRINGS) {
        if (!bas_expect(&p, '('))
            return;
        bas_val_init(&a1);
        bas_expr(&p, &a1);
        if (bas_errmsg)
            return;
        if (!bas_isnum(&a1)) {
            bas_error("Type mismatch");
            return;
        }
        n = (int)a1.f;
        if (!bas_expect(&p, ',')) {
            return;
        }
        bas_val_init(&a2);
        bas_expr(&p, &a2);
        if (bas_errmsg)
            return;
        if (!bas_expect(&p, ')'))
            return;
        if (a2.type == BT_STR)
            i = a2.s[0];
        else {
            i = (int)a2.f;
            if (i < 0 || i > 255) {
                bas_error("Illegal function call");
                return;
            }
        }
        if (n < 0 || n > 1024) {
            bas_error("Illegal function call");
            return;
        }
        nu = (char *)malloc(n + 1);
        if (nu == NULL) {
            bas_error("Out of memory");
            return;
        }
        for (start = 0; start < n; start++)
            nu[start] = i;
        nu[n] = '\0';
        bas_val_free(&a2);
        out->type = BT_STR;
        out->s = nu;
        out->owned = 1;
        *tp = p;
        return;
    }

    if (k == KW_INSTR) {
        if (!bas_expect(&p, '('))
            return;
        bas_val_init(&a1);
        bas_expr(&p, &a1);
        if (bas_errmsg)
            return;
        if (bas_tok_isop(p, ',') && bas_isnum(&a1)) {
            /* INSTR(start, big, small) */
            if (!bas_isnum(&a1)) {
                bas_error("Type mismatch");
                return;
            }
            start = (int)a1.f;
            p++;
            bas_val_init(&a1);
            bas_expr(&p, &a1);
            if (bas_errmsg)
                return;
        } else
            start = 1;
        if (a1.type != BT_STR) {
            bas_error("Type mismatch");
            return;
        }
        if (!bas_expect(&p, ',')) {
            bas_val_free(&a1);
            return;
        }
        bas_val_init(&a2);
        bas_expr(&p, &a2);
        if (bas_errmsg) {
            bas_val_free(&a1);
            return;
        }
        if (!bas_expect(&p, ')')) {
            bas_val_free(&a1);
            bas_val_free(&a2);
            return;
        }
        if (a2.type != BT_STR) {
            bas_error("Type mismatch");
            bas_val_free(&a1);
            return;
        }
        out->type = BT_INT;
        out->f = 0;
        if (start < 1)
            start = 1;
        s1 = &a1.s[start - 1];
        n = slen(a2.s);
        if (n == 0)
            out->f = start;
        else {
            i = 0;
            while (s1[i] != '\0') {
                len = 0;
                while (len < n && s1[i + len] != '\0' &&
                       s1[i + len] == a2.s[len])
                    len++;
                if (len == n) {
                    out->f = start + i;
                    break;
                }
                i++;
            }
        }
        bas_val_free(&a1);
        bas_val_free(&a2);
        *tp = p;
        return;
    }

    bas_error("Syntax error");
}

/* ---- lvalues -------------------------------------------------------------- */

static int bas_lvalue(int *tp, struct basic_var **var, int *hasidx, int *idx)
{
    struct basic_var *v;
    struct bas_val iv;
    int p;

    p = *tp;
    if (p >= bas_ntoks || bas_toks[p].kind != TK_ID) {
        bas_error("Syntax error");
        return 0;
    }
    v = bas_tok_var(p, 1);
    if (v == NULL)
        return 0;
    if (v->is_const) {
        bas_error("Duplicate definition");
        return 0;
    }
    p++;
    *hasidx = 0;
    *idx = 0;
    if (bas_tok_isop(p, '(')) {
        p++;
        bas_val_init(&iv);
        bas_expr(&p, &iv);
        if (bas_errmsg)
            return 0;
        if (!bas_isnum(&iv)) {
            bas_error("Type mismatch");
            return 0;
        }
        if (bas_tok_isop(p, ',')) {
            bas_error("Only one dimension for now");
            return 0;
        }
        if (!bas_expect(&p, ')'))
            return 0;
        *hasidx = 1;
        *idx = (int)iv.f;
        if (!v->is_array) {
            if (!bas_array_make(v, 0, 10))
                return 0;
        }
    }
    *var = v;
    *tp = p;
    return 1;
}

/* ---- line scanning (skipping over blocks) ---------------------------------- */

/* classify the statement at token pos p (top level). A single line IF
 * returns BC_SLIFF: the rest of its line belongs to it. */
static int bas_stmt_class(int p)
{
    int q, k;

    if (bas_toks[p].kind != TK_KW)
        return BC_OTHER;
    k = bas_toks[p].ival;
    if (k == KW_IF || k == KW_ELSEIF) {
        q = p + 1;
        while (q < bas_ntoks &&
               !(bas_toks[q].kind == TK_KW && bas_toks[q].ival == KW_THEN))
            q++;
        if (q + 1 < bas_ntoks && !bas_real_eol(q + 1))
            return BC_SLIFF;
        return k == KW_IF ? BC_IF : BC_ELSEIF;
    }
    if (k == KW_ELSE)
        return BC_ELSE;
    if (k == KW_SELECT)
        return BC_SELECT;
    if (k == KW_END) {
        if (p + 1 < bas_ntoks && bas_toks[p + 1].kind == TK_KW) {
            if (bas_toks[p + 1].ival == KW_IF)
                return BC_ENDIF;
            if (bas_toks[p + 1].ival == KW_SELECT)
                return BC_ENDSEL;
        }
        return BC_OTHER;
    }
    if (k == KW_CASE)
        return BC_CASE;
    if (k == KW_DO)
        return BC_DO;
    if (k == KW_LOOP)
        return BC_LOOP;
    if (k == KW_WHILE)
        return BC_WHILE;
    if (k == KW_WEND)
        return BC_WEND;
    if (k == KW_FOR)
        return BC_FOR;
    if (k == KW_NEXT)
        return BC_NEXT;
    return BC_OTHER;
}

/* Scan forward from (line, pos) for the next top level statement whose
 * class is in targets[]. Statements in opens[] nest; the closes[]
 * statement of a nested one closes it. A close at depth 0 must be one
 * of the targets. Returns 0 found, 1 past the end of the program. */
static int bas_scan(int line, int pos, int *targets, int nt,
                    int *opens, int no, int *closes, int nc,
                    int *out_line, int *out_pos)
{
    int depth = 0, p, cls, i, stop;

    while (line < bas_nlines) {
        bas_lex(line);
        p = pos;
        pos = 0;
        for (;;) {
            while (bas_tok_isop(p, ':'))
                p++;
            if (p >= bas_ntoks || bas_toks[p].kind == TK_EOL)
                break;
            cls = bas_stmt_class(p);
            if (depth == 0) {
                stop = 0;
                for (i = 0; i < nt; i++)
                    if (targets[i] == cls)
                        stop = 1;
                if (stop) {
                    *out_line = line;
                    *out_pos = p;
                    return 0;
                }
            } else {
                for (i = 0; i < nc; i++)
                    if (closes[i] == cls) {
                        depth--;
                        break;
                    }
            }
            for (i = 0; i < no; i++)
                if (opens[i] == cls)
                    depth++;
            if (cls == BC_SLIFF)
                break;                 /* the line is one unit */
            while (p < bas_ntoks && bas_toks[p].kind != TK_EOL &&
                   !(bas_toks[p].kind == TK_OP && bas_toks[p].ival == ':'))
                p++;
        }
        line++;
    }
    *out_line = bas_nlines;
    *out_pos = 0;
    return 1;
}

/* where execution continues after the statement at line/pos: the next
 * ':' statement on that line, or the next line */
static void bas_after(int line, int pos, int *oline, int *opos)
{
    int p;

    if (line >= bas_nlines) {
        *oline = bas_nlines;
        *opos = 0;
        return;
    }
    bas_lex(line);
    p = pos;
    while (p < bas_ntoks && bas_toks[p].kind != TK_EOL &&
           !(bas_toks[p].kind == TK_OP && bas_toks[p].ival == ':'))
        p++;
    if (bas_tok_isop(p, ':')) {
        *oline = line;
        *opos = p + 1;
    } else {
        *oline = line + 1;
        *opos = 0;
    }
}

static int bas_jump(int line, int pos)
{
    bas_jline = line;
    bas_jpos = pos;
    return BR_JUMP;
}

/* a GOTO/GOSUB target: an expression, then a line-number lookup */
static int bas_jumpnum(int *tp, int *outidx)
{
    struct bas_val e;
    int n, i;

    bas_val_init(&e);
    bas_expr(tp, &e);
    if (bas_errmsg)
        return 0;
    if (!bas_isnum(&e)) {
        bas_error("Type mismatch");
        return 0;
    }
    n = (int)e.f;
    for (i = 0; i < bas_nlines; i++)
        if (bas_lines[i].num == n) {
            *outidx = i;
            return 1;
        }
    bas_error("Undefined line number");
    return 0;
}

static int bas_find_line(int num)
{
    int i;

    for (i = 0; i < bas_nlines; i++)
        if (bas_lines[i].num == num)
            return i;
    return -1;
}

/* ---- statements -------------------------------------------------------------- */

static int bas_exec_stmt(int *tp);

static int bas_st_assign(int *tp)
{
    struct basic_var *v;
    struct bas_val e;
    int hasidx, idx;

    if (!bas_lvalue(tp, &v, &hasidx, &idx))
        return BR_ERR;
    if (!bas_expect(tp, '='))
        return BR_ERR;
    bas_val_init(&e);
    bas_expr(tp, &e);
    if (bas_errmsg)
        return BR_ERR;
    bas_assign(v, hasidx, idx, &e);
    bas_val_free(&e);
    if (bas_errmsg)
        return BR_ERR;
    return BR_CONT;
}

static int bas_print_body(int *tp)
{
    struct bas_val v;
    int newline = 1, target, n;

    for (;;) {
        if (*tp >= bas_ntoks || bas_toks[*tp].kind == TK_EOL ||
            bas_tok_isop(*tp, ':'))
            break;
        if (bas_tok_isop(*tp, ';')) {
            (*tp)++;
            /* a separator BETWEEN items keeps the final newline; only
             * a trailing one (nothing after it) suppresses it, as in
             * QBasic: PRINT "A"; "B" ends the line, PRINT "A"; does not */
            if (*tp >= bas_ntoks || bas_toks[*tp].kind == TK_EOL ||
                bas_tok_isop(*tp, ':'))
                newline = 0;
            continue;
        }
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            target = (bas_col / BAS_TAB_ZONE + 1) * BAS_TAB_ZONE;
            while (bas_col < target)
                bas_outc(' ');
            if (*tp >= bas_ntoks || bas_toks[*tp].kind == TK_EOL ||
                bas_tok_isop(*tp, ':'))
                newline = 0;
            continue;
        }
        if (bas_toks[*tp].kind == TK_KW &&
            bas_toks[*tp].ival == KW_TAB) {
            (*tp)++;
            if (!bas_expect(tp, '('))
                return BR_ERR;
            bas_val_init(&v);
            bas_expr(tp, &v);
            if (bas_errmsg)
                return BR_ERR;
            if (!bas_isnum(&v)) {
                bas_error("Type mismatch");
                return BR_ERR;
            }
            if (!bas_expect(tp, ')'))
                return BR_ERR;
            n = (int)v.f;
            if (n < 1)
                n = 1;
            if (n > 80)
                n = 80;
            while (bas_col < n - 1)
                bas_outc(' ');
            continue;
        }
        if (bas_toks[*tp].kind == TK_KW &&
            bas_toks[*tp].ival == KW_SPC) {
            (*tp)++;
            if (!bas_expect(tp, '('))
                return BR_ERR;
            bas_val_init(&v);
            bas_expr(tp, &v);
            if (bas_errmsg)
                return BR_ERR;
            if (!bas_isnum(&v)) {
                bas_error("Type mismatch");
                return BR_ERR;
            }
            if (!bas_expect(tp, ')'))
                return BR_ERR;
            n = (int)v.f;
            if (n < 0)
                n = 0;
            if (n > 255)
                n = 255;
            while (n > 0) {
                bas_outc(' ');
                n--;
            }
            continue;
        }
        bas_val_init(&v);
        bas_expr(tp, &v);
        if (bas_errmsg)
            return BR_ERR;
        bas_outnum(&v);
        bas_val_free(&v);
        /* after an item: a separator, ':' or the end must follow */
        if (!(*tp >= bas_ntoks || bas_toks[*tp].kind == TK_EOL ||
              bas_tok_isop(*tp, ':') || bas_tok_isop(*tp, ';') ||
              bas_tok_isop(*tp, ','))) {
            bas_error("Syntax error");
            return BR_ERR;
        }
    }
    if (newline)
        bas_outc('\n');
    v32term_flush();
    return BR_CONT;
}


/* ---- files: OPEN, CLOSE, PRINT #, WRITE #, INPUT #, LINE INPUT #, EOF, INPUT$(n, #f) ----------------
 * A V32DOS file is read or written whole in memory by the system (os->fopen, fgetc, fputc, fclose), one
 * character at a time whatever the volume's addressing; an output file reaches its volume at CLOSE. */

static int bas_at_end(int p)
{
    return p >= bas_ntoks || bas_toks[p].kind == TK_EOL || bas_tok_isop(p, ':');
}

/* [#]n: a file number */
static int bas_filenum(int *tp, int *n)
{
    struct bas_val e;

    if (bas_tok_isop(*tp, '#'))
        (*tp)++;
    bas_val_init(&e);
    bas_expr(tp, &e);
    if (bas_errmsg)
        return 0;
    if (!bas_isnum(&e)) {
        bas_error("Type mismatch");
        return 0;
    }
    *n = (int)e.f;
    return 1;
}

/* file n, which must be open in this mode (1 input, 2 output); NULL with an error if not */
static struct bas_file *bas_getfile(int n, int mode)
{
    if (n < 1 || n > BAS_MAX_FILES || !bas_files[n].used) {
        bas_error("Bad file number");
        return NULL;
    }
    if (bas_files[n].mode != mode) {
        bas_error("Bad file mode");
        return NULL;
    }
    return &bas_files[n];
}

/* the next character of an input file, or -1 at its end */
static int bas_fgetc(struct bas_file *f)
{
    int c;

    if (f->pk >= 0) {
        c = f->pk;
        f->pk = -2;
        return c;
    }
    if (f->pos >= f->size)
        return -1;
    c = dos_fgetc(f->h);
    if (c < 0) {
        f->pos = f->size;
        return -1;
    }
    f->pos++;
    return c & 255;
}

static int bas_feof(struct bas_file *f)
{
    return f->pk < 0 && f->pos >= f->size;
}

/* the end of a line was read as c ('\r' or '\n'): a CR LF pair is one end */
static void bas_eol(struct bas_file *f, int c)
{
    if (c == '\r') {
        c = bas_fgetc(f);
        if (c != '\n' && c >= 0)
            f->pk = c;
    }
}

/* the next line of an input file into buf (BAS_FLINE - 1 characters at most; the rest of a longer line is dropped):
 * 0 at the end of the file */
static int bas_file_line(struct bas_file *f, char *buf)
{
    int c, n = 0;

    if (bas_feof(f))
        return 0;
    for (;;) {
        c = bas_fgetc(f);
        if (c < 0)
            break;
        if (c == '\n' || c == '\r') {
            bas_eol(f, c);
            break;
        }
        if (n < BAS_FLINE - 1)
            buf[n++] = c;
    }
    buf[n] = '\0';
    return 1;
}

/* the next field of an INPUT # into buf (a quoted one without its quotes): fields end at a comma or a line
 * end, and blanks and blank lines before one are skipped. 0 at the end of the file. */
static int bas_file_field(struct bas_file *f, char *buf, int *quoted)
{
    int c, n = 0;

    do
        c = bas_fgetc(f);
    while (c == ' ' || c == '\t' || c == '\r' || c == '\n');
    if (c < 0)
        return 0;
    *quoted = 0;
    if (c == '"') {
        *quoted = 1;
        for (;;) {
            c = bas_fgetc(f);
            if (c < 0 || c == '"')
                break;
            if (n < BAS_LINE_MAX - 1)
                buf[n++] = c;
        }
        do
            c = bas_fgetc(f);
        while (c == ' ' || c == '\t');
        if (c != ',' && c != '\r' && c != '\n' && c >= 0)
            f->pk = c;                  /* not a separator: it begins the next field */
        else
            bas_eol(f, c);
    } else {
        while (c >= 0 && c != ',' && c != '\r' && c != '\n') {
            if (n < BAS_LINE_MAX - 1)
                buf[n++] = c;
            c = bas_fgetc(f);
        }
        bas_eol(f, c);
        while (n > 0 && (buf[n - 1] == ' ' || buf[n - 1] == '\t'))
            n--;
    }
    buf[n] = '\0';
    return 1;
}

/* store an item (READ's DATA, INPUT #'s field) in a variable: a number needs a number */
static int bas_assign_item(struct basic_var *v, int hasidx, int idx, char *buf, int quoted)
{
    struct bas_val e;
    char *end;

    bas_val_init(&e);
    if (v->type == BT_STR) {
        e.type = BT_STR;
        e.s = buf;
    } else {
        e.type = BT_FLT;
        if (quoted) {
            bas_error("Syntax error");
            return 0;
        }
        if (buf[0] != '\0') {
            e.f = bas_atof(buf, &end);
            if (*end != '\0') {
                bas_error("Syntax error");
                return 0;
            }
        }
    }
    bas_assign(v, hasidx, idx, &e);
    return bas_errmsg == NULL;
}

/* INPUT #n, v[, v ...]: *tp is at the '#' */
static int bas_st_finput(int *tp)
{
    char buf[BAS_LINE_MAX];
    struct bas_file *f;
    struct basic_var *v;
    int n, hasidx, idx, quoted;

    if (!bas_filenum(tp, &n))
        return BR_ERR;
    f = bas_getfile(n, 1);
    if (f == NULL || !bas_expect(tp, ','))
        return BR_ERR;
    for (;;) {
        if (!bas_lvalue(tp, &v, &hasidx, &idx))
            return BR_ERR;
        if (!bas_file_field(f, buf, &quoted)) {
            bas_error("Input past end of file");
            return BR_ERR;
        }
        if (!bas_assign_item(v, hasidx, idx, buf, quoted))
            return BR_ERR;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        return BR_CONT;
    }
}

/* LINE INPUT #n, v$: *tp is at the '#' */
static int bas_st_flineinput(int *tp)
{
    char buf[BAS_FLINE];
    struct bas_file *f;
    struct basic_var *v;
    struct bas_val e;
    int n, hasidx, idx;

    if (!bas_filenum(tp, &n))
        return BR_ERR;
    f = bas_getfile(n, 1);
    if (f == NULL || !bas_expect(tp, ','))
        return BR_ERR;
    if (!bas_lvalue(tp, &v, &hasidx, &idx))
        return BR_ERR;
    if (v->type != BT_STR) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    if (!bas_file_line(f, buf)) {
        bas_error("Input past end of file");
        return BR_ERR;
    }
    bas_val_init(&e);
    e.type = BT_STR;
    e.s = buf;
    bas_assign(v, hasidx, idx, &e);
    return bas_errmsg ? BR_ERR : BR_CONT;
}

/* close file n (the entry is free afterwards, whatever happened) */
static void bas_file_close(int n)
{
    struct bas_file *f = &bas_files[n];

    if (!f->used)
        return;
    f->used = 0;
    if (dos_fclose(f->h) < 0)
        bas_error(bas_ioerr());
}

/* OPEN name$ FOR INPUT | OUTPUT | APPEND AS [#]n */
static int bas_st_open(int *tp)
{
    struct bas_val nm;
    struct bas_file *f;
    int mode, n, h, h0, c, i;

    (*tp)++;
    bas_val_init(&nm);
    bas_expr(tp, &nm);
    if (bas_errmsg)
        return BR_ERR;
    if (nm.type != BT_STR) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_FOR)) {
        bas_error("Syntax error");
        bas_val_free(&nm);
        return BR_ERR;
    }
    (*tp)++;
    mode = 0;
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_INPUT)
        mode = 1;
    else if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID && streq(bas_toks[*tp].name, "OUTPUT"))
        mode = 2;
    else if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID && streq(bas_toks[*tp].name, "APPEND"))
        mode = 3;
    (*tp)++;
    if (mode == 0 || !(*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_AS)) {
        bas_error("Syntax error");
        bas_val_free(&nm);
        return BR_ERR;
    }
    (*tp)++;
    if (!bas_filenum(tp, &n)) {
        bas_val_free(&nm);
        return BR_ERR;
    }
    if (n < 1 || n > BAS_MAX_FILES)
        bas_error("Bad file number");
    else if (bas_files[n].used)
        bas_error("File already open");
    else if (slen(nm.s) > DOS_MAX_PATH)
        bas_error("Path not found");
    else
        for (i = 1; i <= BAS_MAX_FILES; i++) {      /* the same file twice */
            if (!bas_files[i].used)
                continue;
            for (c = 0; upch(bas_files[i].name[c]) == upch(nm.s[c]) && nm.s[c] != '\0'; c++)
                ;
            if (bas_files[i].name[c] == '\0' && nm.s[c] == '\0')
                bas_error("File already open");
        }
    if (bas_errmsg) {
        bas_val_free(&nm);
        return BR_ERR;
    }
    f = &bas_files[n];
    f->pos = 0;
    f->size = 0;
    f->pk = -2;
    f->col = 0;
    if (mode == 1) {
        h = dos_fopen(nm.s, 0);
        if (h >= 0)
            f->size = os->fsize(h);
    } else {
        h0 = -1;
        if (mode == 3)                  /* APPEND: the old text comes first */
            h0 = dos_fopen(nm.s, 0);
        h = dos_fopen(nm.s, 1);
        if (h < 0 && h0 >= 0)
            dos_fclose(h0);
        else if (h0 >= 0) {
            while ((c = dos_fgetc(h0)) >= 0)
                if (os->fputc(h, c & 255) < 0) {
                    dos_fclose(h0);
                    dos_fclose(h);
                    bas_error(bas_ioerr());
                    bas_val_free(&nm);
                    return BR_ERR;
                }
            dos_fclose(h0);
        }
    }
    if (h < 0) {
        bas_error(bas_ioerr());
        bas_val_free(&nm);
        return BR_ERR;
    }
    f->used = 1;
    f->mode = mode == 1 ? 1 : 2;
    f->h = h;
    scopy(f->name, nm.s);
    bas_val_free(&nm);
    return BR_CONT;
}

/* CLOSE [[#]n [, [#]n ...]]: no number closes every file */
static int bas_st_close(int *tp)
{
    int n;

    (*tp)++;
    if (bas_at_end(*tp)) {
        for (n = 1; n <= BAS_MAX_FILES; n++)
            bas_file_close(n);
        return bas_errmsg ? BR_ERR : BR_CONT;
    }
    for (;;) {
        if (!bas_filenum(tp, &n))
            return BR_ERR;
        if (n < 1 || n > BAS_MAX_FILES) {
            bas_error("Bad file number");
            return BR_ERR;
        }
        bas_file_close(n);              /* a number that is not open is ignored, as in QBasic */
        if (bas_errmsg)
            return BR_ERR;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        return BR_CONT;
    }
}

/* PRINT [#n,] ... : a file takes the text the screen would */
static int bas_st_print(int *tp)
{
    struct bas_file *f;
    int n, r, sc;

    (*tp)++;
    if (!bas_tok_isop(*tp, '#'))
        return bas_print_body(tp);
    if (!bas_filenum(tp, &n))
        return BR_ERR;
    f = bas_getfile(n, 2);
    if (f == NULL)
        return BR_ERR;
    if (bas_tok_isop(*tp, ','))
        (*tp)++;
    else if (!bas_at_end(*tp)) {
        bas_error("Syntax error");
        return BR_ERR;
    }
    sc = bas_col;
    bas_col = f->col;
    bas_ofile = n;
    r = bas_print_body(tp);
    f->col = bas_col;
    bas_col = sc;
    bas_ofile = 0;
    return r;
}

/* WRITE [#n,] a, b$ ... : items with commas between, strings in quotes, numbers with no blank */
static int bas_st_write(int *tp)
{
    char buf[40];
    struct bas_file *f = NULL;
    struct bas_val v;
    int n, sc = 0, r = BR_CONT, first = 1;

    (*tp)++;
    if (bas_tok_isop(*tp, '#')) {
        if (!bas_filenum(tp, &n))
            return BR_ERR;
        f = bas_getfile(n, 2);
        if (f == NULL)
            return BR_ERR;
        if (bas_tok_isop(*tp, ','))
            (*tp)++;
        sc = bas_col;
        bas_col = f->col;
        bas_ofile = n;
    }
    while (!bas_at_end(*tp)) {
        if (!first) {
            if (!bas_tok_isop(*tp, ',')) {
                bas_error("Syntax error");
                r = BR_ERR;
                break;
            }
            (*tp)++;
            bas_outc(',');
        }
        first = 0;
        bas_val_init(&v);
        bas_expr(tp, &v);
        if (bas_errmsg) {
            r = BR_ERR;
            break;
        }
        if (v.type == BT_STR) {
            bas_outc('"');
            bas_outs(v.s);
            bas_outc('"');
        } else {
            if (v.type == BT_INT)
                bas_itoa((int)v.f, buf, 0);
            else
                bas_ftoa(v.f, buf, 0);
            bas_outs(buf);
        }
        bas_val_free(&v);
    }
    if (r == BR_CONT)
        bas_outc('\n');
    if (f != NULL) {
        f->col = bas_col;
        bas_col = sc;
        bas_ofile = 0;
    }
    v32term_flush();
    return bas_errmsg ? BR_ERR : r;
}

/* erase the last character on the screen (not written as the string "\b \b": a control code in a literal
 * makes v32c++ put a hidden array before `os`, which a module cannot have) */
static void bas_rubout(void)
{
    v32term_putc(8);
    v32term_putc(' ');
    v32term_putc(8);
}

/* read a line from the keyboard, with echo. 0 ok, -1 ESC was pressed */
static int bas_readline(char *buf)
{
    int i = 0, c;

    for (;;) {
        c = dos_raw_key();
        if (c == 13 || c == 10) {
            bas_outc('\n');
            break;
        }
        if (c == 27)
            return -1;
        if (c == 8 || c == 127) {
            if (i > 0) {
                i--;
                bas_rubout();
                v32term_flush();
                if (bas_col > 0)
                    bas_col--;
            }
            continue;
        }
        if (c >= 32 && c < 127 && i < BAS_LINE_MAX - 1) {
            buf[i] = c;
            i++;
            bas_outc(c);
            v32term_flush();
        }
    }
    buf[i] = '\0';
    return 0;
}

static int bas_st_input(int *tp)
{
    char buf[BAS_LINE_MAX];
    char *p, *q, *end, *s;
    struct bas_val e;
    float fv;
    int n = 0, i, ok, c, done;

    (*tp)++;
    if (bas_tok_isop(*tp, '#'))
        return bas_st_finput(tp);
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_STR) {
        bas_outs(bas_toks[*tp].sval);
        (*tp)++;
        if (bas_tok_isop(*tp, ';')) {
            bas_outs("? ");
            (*tp)++;
        } else if (bas_tok_isop(*tp, ','))
            (*tp)++;
        else {
            bas_error("Syntax error");
            return BR_ERR;
        }
    } else
        bas_outs("? ");
    for (;;) {
        if (n >= BAS_MAX_INPUTS) {
            bas_error("Too many variables");
            return BR_ERR;
        }
        if (!bas_lvalue(tp, &bas_ivars[n], &bas_ihasidx[n],
                        &bas_iidx[n]))
            return BR_ERR;
        n++;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        break;
    }
    for (;;) {
        v32term_flush();
        if (bas_readline(buf)) {
            bas_error("Break");
            return BR_ERR;
        }
        ok = 1;
        p = buf;
        for (i = 0; i < n; i++) {
            while (*p == ' ' || *p == '\t')
                p++;
            q = p;
            while (*q != '\0' && *q != ',')
                q++;
            c = *q;
            *q = '\0';
            /* trim the trailing spaces of the piece */
            s = q;
            while (s > p && (s[-1] == ' ' || s[-1] == '\t'))
                s--;
            *s = '\0';
            done = 1;
            if (bas_ivars[i]->type == BT_STR) {
                bas_val_init(&e);
                e.type = BT_STR;
                e.s = p;
                bas_assign(bas_ivars[i], bas_ihasidx[i], bas_iidx[i], &e);
                if (bas_errmsg)
                    return BR_ERR;
            } else if (p[0] == '\0') {
                done = 0;      /* QBasic: empty input to a number
                                 * asks again ("Redo from start") */
            } else {
                fv = bas_atof(p, &end);
                while (*end == ' ' || *end == '\t')
                    end++;
                if (*end != '\0')
                    done = 0;
                else {
                    bas_val_init(&e);
                    e.type = BT_FLT;
                    e.f = fv;
                    bas_assign(bas_ivars[i], bas_ihasidx[i],
                               bas_iidx[i], &e);
                    if (bas_errmsg)
                        return BR_ERR;
                }
            }
            *q = c;
            if (c == ',')
                p = q + 1;
            else
                p = q;
            if (!done) {
                ok = 0;
                break;
            }
        }
        if (ok)
            break;
        bas_outs("Redo from start\n");
    }
    return BR_CONT;
}

/* LINE INPUT ["prompt";] v$: the whole line, commas and all, no "? " */
static int bas_st_lineinput(int *tp)
{
    char buf[BAS_LINE_MAX];
    struct basic_var *v;
    struct bas_val e;
    int hasidx, idx;

    (*tp) += 2;                         /* LINE INPUT */
    if (bas_tok_isop(*tp, '#'))
        return bas_st_flineinput(tp);
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_STR) {
        bas_outs(bas_toks[*tp].sval);
        (*tp)++;
        if (!bas_tok_isop(*tp, ';') && !bas_tok_isop(*tp, ',')) {
            bas_error("Syntax error");
            return BR_ERR;
        }
        (*tp)++;
    }
    if (!bas_lvalue(tp, &v, &hasidx, &idx))
        return BR_ERR;
    if (v->type != BT_STR) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    v32term_flush();
    if (bas_readline(buf)) {
        bas_error("Break");
        return BR_ERR;
    }
    bas_val_init(&e);
    e.type = BT_STR;
    e.s = buf;
    bas_assign(v, hasidx, idx, &e);
    return bas_errmsg ? BR_ERR : BR_CONT;
}

static int bas_st_if(int *tp)
{
    struct bas_val c;
    int truth, els, depth, p, idx;

    (*tp)++;
    bas_val_init(&c);
    bas_expr(tp, &c);
    if (bas_errmsg)
        return BR_ERR;
    if (!bas_isnum(&c)) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    truth = c.f != 0;
    if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
          bas_toks[*tp].ival == KW_THEN)) {
        bas_error("THEN expected");
        return BR_ERR;
    }
    (*tp)++;
    /* a line number right after THEN is an implicit GOTO */
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_NUM) {
        idx = bas_find_line((int)bas_toks[*tp].fval);
        if (truth) {
            if (idx < 0) {
                bas_error("Undefined line number");
                return BR_ERR;
            }
            return bas_jump(idx, 0);
        }
        return BR_LINE;
    }
    if (*tp >= bas_ntoks || bas_real_eol(*tp)) {
        /* block IF */
        if (bas_nif >= BAS_STACK) {
            bas_error("Too many nested IF");
            return BR_ERR;
        }
        bas_ifs[bas_nif] = truth;
        bas_nif++;
        if (!truth) {
            int targets[3], opens[1], closes[1];
            int L, P;
            targets[0] = BC_ELSEIF;
            targets[1] = BC_ELSE;
            targets[2] = BC_ENDIF;
            opens[0] = BC_IF;
            closes[0] = BC_ENDIF;
            if (bas_scan(bas_pc, *tp, targets, 3, opens, 1, closes, 1,
                         &L, &P)) {
                bas_error("IF without END IF");
                return BR_ERR;
            }
            return bas_jump(L, P);
        }
        return BR_CONT;
    }
    /* single line IF: find OUR else at depth 0 */
    els = -1;
    depth = 0;
    for (p = *tp; p < bas_ntoks && !bas_real_eol(p); p++) {
        if (bas_toks[p].kind == TK_KW && bas_toks[p].ival == KW_IF)
            depth++;
        else if (bas_toks[p].kind == TK_EOL) {      /* an ELSE (see bas_mark_else) */
            if (depth == 0) {
                els = p;
                break;
            }
            depth--;
        }
    }
    if (truth)
        return BR_CONT;                     /* the ELSE branch is dead: its ELSE ends the statement list */
    if (els < 0)
        return BR_LINE;
    *tp = els + 1;
    return BR_CONT;
}

static int bas_st_elseif(int *tp)
{
    struct bas_val c;
    int truth, L, P;
    int targets[3], opens[1], closes[1];

    targets[0] = BC_ELSEIF;
    targets[1] = BC_ELSE;
    targets[2] = BC_ENDIF;
    opens[0] = BC_IF;
    closes[0] = BC_ENDIF;

    if (bas_nif == 0) {
        bas_error("ELSEIF without IF");
        return BR_ERR;
    }
    (*tp)++;
    bas_val_init(&c);
    bas_expr(tp, &c);
    if (bas_errmsg)
        return BR_ERR;
    if (!bas_isnum(&c)) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    truth = c.f != 0;
    if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
          bas_toks[*tp].ival == KW_THEN)) {
        bas_error("THEN expected");
        return BR_ERR;
    }
    (*tp)++;
    if (bas_ifs[bas_nif - 1]) {
        /* an earlier branch ran: skip to ELSE / END IF */
        if (bas_scan(bas_pc, *tp, targets, 3, opens, 1, closes, 1,
                     &L, &P)) {
            bas_error("IF without END IF");
            return BR_ERR;
        }
        return bas_jump(L, P);
    }
    if (truth) {
        bas_ifs[bas_nif - 1] = 1;
        return BR_CONT;
    }
    if (bas_scan(bas_pc, *tp, targets, 3, opens, 1, closes, 1, &L, &P)) {
        bas_error("IF without END IF");
        return BR_ERR;
    }
    return bas_jump(L, P);
}

static int bas_st_else(int *tp)
{
    int L, P;
    int targets[1], opens[1], closes[1];

    targets[0] = BC_ENDIF;
    opens[0] = BC_IF;
    closes[0] = BC_ENDIF;

    if (bas_nif == 0) {
        bas_error("ELSE without IF");
        return BR_ERR;
    }
    (*tp)++;
    if (bas_ifs[bas_nif - 1]) {
        if (bas_scan(bas_pc, *tp, targets, 1, opens, 1, closes, 1,
                     &L, &P)) {
            bas_error("IF without END IF");
            return BR_ERR;
        }
        return bas_jump(L, P);
    }
    bas_ifs[bas_nif - 1] = 1;
    return BR_CONT;
}

static int bas_st_end(int *tp)
{
    (*tp)++;
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
        bas_toks[*tp].ival == KW_IF) {
        (*tp)++;
        if (bas_nif == 0) {
            bas_error("END IF without IF");
            return BR_ERR;
        }
        bas_nif--;
        return BR_CONT;
    }
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
        bas_toks[*tp].ival == KW_SELECT) {
        (*tp)++;
        if (bas_nsel == 0) {
            bas_error("END SELECT without SELECT");
            return BR_ERR;
        }
        bas_val_free(&bas_sels[bas_nsel - 1].value);
        bas_nsel--;
        return BR_CONT;
    }
    return BR_END;
}

static int bas_st_for(int *tp)
{
    struct basic_var *v;
    struct bas_val e;
    int rl, rp;

    (*tp)++;
    if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID)) {
        bas_error("Syntax error");
        return BR_ERR;
    }
    v = bas_tok_var(*tp, 1);
    if (v == NULL)
        return BR_ERR;
    if (v->type == BT_STR) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    if (v->is_const) {
        bas_error("Duplicate definition");
        return BR_ERR;
    }
    (*tp)++;
    if (!bas_expect(tp, '='))
        return BR_ERR;
    bas_val_init(&e);
    bas_expr(tp, &e);
    if (bas_errmsg)
        return BR_ERR;
    if (!bas_isnum(&e)) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    v->f = (v->type == BT_INT) ? bas_round(e.f) : e.f;
    if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
          bas_toks[*tp].ival == KW_TO)) {
        bas_error("TO expected");
        return BR_ERR;
    }
    (*tp)++;
    bas_val_init(&e);
    bas_expr(tp, &e);                    /* the limit */
    if (bas_errmsg)
        return BR_ERR;
    if (!bas_isnum(&e)) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    if (bas_nfor >= BAS_STACK) {
        bas_error("Too many nested FOR");
        return BR_ERR;
    }
    bas_fors[bas_nfor].var = v;
    bas_fors[bas_nfor].limit = e.f;
    bas_fors[bas_nfor].step = 1;
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
        bas_toks[*tp].ival == KW_STEP) {
        (*tp)++;
        bas_val_init(&e);
        bas_expr(tp, &e);                /* the step */
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&e)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        bas_fors[bas_nfor].step = e.f;
    }
    bas_after(bas_pc, *tp, &rl, &rp);
    bas_fors[bas_nfor].line = rl;
    bas_fors[bas_nfor].pos = rp;
    bas_nfor++;
    /* the test runs before the first pass, as in QBasic */
    if (bas_fors[bas_nfor - 1].step >= 0 ?
        v->f > bas_fors[bas_nfor - 1].limit :
        v->f < bas_fors[bas_nfor - 1].limit) {
        int targets[1], opens[1], closes[1];
        int L, P;
        targets[0] = BC_NEXT;
        opens[0] = BC_FOR;
        closes[0] = BC_NEXT;
        if (bas_scan(rl, rp, targets, 1, opens, 1, closes, 1, &L, &P)) {
            bas_error("FOR without NEXT");
            return BR_ERR;
        }
        return bas_jump(L, P);
    }
    return BR_CONT;
}

static int bas_st_next(int *tp)
{
    struct bas_for *f;
    struct basic_var *v;
    int found, again;

    (*tp)++;
    for (;;) {
        if (bas_nfor == 0) {
            bas_error("NEXT without FOR");
            return BR_ERR;
        }
        f = &bas_fors[bas_nfor - 1];
        found = 1;
        if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID) {
            found = 0;
            while (bas_nfor > 0) {
                f = &bas_fors[bas_nfor - 1];
                if (f->var == bas_tok_var(*tp, 0)) {
                    found = 1;
                    break;
                }
                bas_nfor--;              /* an inner loop ends here */
            }
            (*tp)++;
            if (!found) {
                bas_error("NEXT without FOR");
                return BR_ERR;
            }
        }
        v = f->var;
        v->f = v->f + f->step;
        if (v->type == BT_INT)
            v->f = bas_round(v->f);
        again = (f->step >= 0) ? (v->f <= f->limit) :
                                 (v->f >= f->limit);
        bas_nfor--;
        if (again) {
            bas_nfor++;                  /* run another pass */
            return bas_jump(f->line, f->pos);
        }
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;                    /* NEXT I, J */
        }
        if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID)
            continue;
        return BR_CONT;
    }
}

static int bas_st_while(int *tp)
{
    struct bas_val c;
    int sp, rl, rp, L, P;
    int targets[1], opens[1], closes[1];

    targets[0] = BC_WEND;
    opens[0] = BC_WHILE;
    closes[0] = BC_WEND;

    sp = *tp;
    (*tp)++;
    bas_val_init(&c);
    bas_expr(tp, &c);
    if (bas_errmsg)
        return BR_ERR;
    if (!bas_isnum(&c)) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    if (c.f != 0) {
        if (bas_nwh >= BAS_STACK) {
            bas_error("Too many nested WHILE");
            return BR_ERR;
        }
        bas_whs[bas_nwh][0] = bas_pc;
        bas_whs[bas_nwh][1] = sp;
        bas_nwh++;
        return BR_CONT;
    }
    bas_after(bas_pc, *tp, &rl, &rp);
    if (bas_scan(rl, rp, targets, 1, opens, 1, closes, 1, &L, &P)) {
        bas_error("WHILE without WEND");
        return BR_ERR;
    }
    bas_after(L, P, &rl, &rp);
    return bas_jump(rl, rp);
}

static int bas_st_wend(int *tp)
{
    (*tp)++;
    if (bas_nwh == 0) {
        bas_error("WEND without WHILE");
        return BR_ERR;
    }
    bas_nwh--;
    return bas_jump(bas_whs[bas_nwh][0], bas_whs[bas_nwh][1]);
}

static int bas_st_do(int *tp)
{
    struct bas_val c;
    int rl, rp, L, P, untilflag, pass, dopos;
    int targets[1], opens[1], closes[1];

    targets[0] = BC_LOOP;
    opens[0] = BC_DO;
    closes[0] = BC_LOOP;

    dopos = *tp;                        /* LOOP comes back to the DO itself */
    (*tp)++;
    untilflag = 0;
    pass = 1;
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
        (bas_toks[*tp].ival == KW_WHILE || bas_toks[*tp].ival == KW_UNTIL)) {
        untilflag = bas_toks[*tp].ival == KW_UNTIL;
        (*tp)++;
        bas_val_init(&c);
        bas_expr(tp, &c);
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&c)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        pass = untilflag ? (c.f == 0) : (c.f != 0);
    }
    bas_after(bas_pc, *tp, &rl, &rp);
    if (pass) {
        if (bas_ndo >= BAS_STACK) {
            bas_error("Too many nested DO");
            return BR_ERR;
        }
        bas_dos[bas_ndo][0] = bas_pc;
        bas_dos[bas_ndo][1] = dopos;
        bas_ndo++;
        return BR_CONT;
    }
    if (bas_scan(rl, rp, targets, 1, opens, 1, closes, 1, &L, &P)) {
        bas_error("DO without LOOP");
        return BR_ERR;
    }
    bas_after(L, P, &rl, &rp);
    return bas_jump(rl, rp);
}

static int bas_st_loop(int *tp)
{
    struct bas_val c;
    int untilflag, pass;

    (*tp)++;
    if (bas_ndo == 0) {
        bas_error("LOOP without DO");
        return BR_ERR;
    }
    if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
        (bas_toks[*tp].ival == KW_WHILE || bas_toks[*tp].ival == KW_UNTIL)) {
        untilflag = bas_toks[*tp].ival == KW_UNTIL;
        (*tp)++;
        bas_val_init(&c);
        bas_expr(tp, &c);
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&c)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        pass = untilflag ? (c.f == 0) : (c.f != 0);
        bas_ndo--;
        if (pass)                       /* the DO runs again and pushes again */
            return bas_jump(bas_dos[bas_ndo][0], bas_dos[bas_ndo][1]);
        return BR_CONT;
    }
    bas_ndo--;
    return bas_jump(bas_dos[bas_ndo][0], bas_dos[bas_ndo][1]);
}

static int bas_st_select(int *tp)
{
    struct bas_val v;
    struct bas_sel *s;

    (*tp)++;
    if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
          bas_toks[*tp].ival == KW_CASE)) {
        bas_error("CASE expected");
        return BR_ERR;
    }
    (*tp)++;
    bas_val_init(&v);
    bas_expr(tp, &v);
    if (bas_errmsg)
        return BR_ERR;
    if (bas_nsel >= BAS_STACK) {
        bas_error("Too many nested SELECT");
        return BR_ERR;
    }
    s = &bas_sels[bas_nsel];
    bas_nsel++;
    s->matched = 0;
    bas_val_init(&s->value);
    s->value.type = v.type;
    s->value.f = v.f;
    s->value.s = NULL;
    if (v.type == BT_STR) {
        /* keep a copy: the value must outlive this line */
        s->value.s = bas_clone(v.s);
        s->value.owned = 1;
        bas_val_free(&v);
        if (bas_errmsg) {
            bas_nsel--;
            return BR_ERR;
        }
    }
    return BR_CONT;
}

/* a relation test for CASE IS, on a -1/0/1 compare result */
static int bas_case_is(int r, int op)
{
    if (op == '=')
        return r == 0;
    if (op == OP_NE)
        return r != 0;
    if (op == '<')
        return r < 0;
    if (op == '>')
        return r > 0;
    if (op == OP_LE)
        return r <= 0;
    return r >= 0;
}

/* -1/0/1, or 2 on a type mismatch */
static int bas_cmp_val(struct bas_val *a, struct bas_val *b)
{
    if (a->type == BT_STR && b->type == BT_STR)
        return bas_scmp(a->s, b->s);
    if (bas_isnum(a) && bas_isnum(b)) {
        if (a->f < b->f)
            return -1;
        if (a->f > b->f)
            return 1;
        return 0;
    }
    return 2;
}

static int bas_st_case(int *tp)
{
    struct bas_sel *s;
    struct bas_val e1, e2;
    int match, r1, r2, op, L, P;
    int targets[2], opens[1], closes[1];

    targets[0] = BC_CASE;
    targets[1] = BC_ENDSEL;
    opens[0] = BC_SELECT;
    closes[0] = BC_ENDSEL;

    if (bas_nsel == 0) {
        bas_error("CASE without SELECT");
        return BR_ERR;
    }
    s = &bas_sels[bas_nsel - 1];
    if (s->matched) {
        /* a branch already ran: skip to the next CASE / END SELECT */
        (*tp)++;
        if (bas_scan(bas_pc, *tp, targets, 2, opens, 1, closes, 1,
                     &L, &P)) {
            bas_error("SELECT without END SELECT");
            return BR_ERR;
        }
        return bas_jump(L, P);
    }
    (*tp)++;
    match = 0;
    for (;;) {
        if (*tp >= bas_ntoks || bas_toks[*tp].kind == TK_EOL ||
            bas_tok_isop(*tp, ':')) {
            bas_error("Syntax error in CASE");
            return BR_ERR;
        }
        if (bas_toks[*tp].kind == TK_KW &&
            bas_toks[*tp].ival == KW_ELSE) {
            (*tp)++;
            match = 1;
        } else if (bas_toks[*tp].kind == TK_KW &&
                   bas_toks[*tp].ival == KW_IS) {
            (*tp)++;
            if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_OP &&
                  (bas_toks[*tp].ival == '=' || bas_toks[*tp].ival == '<' ||
                   bas_toks[*tp].ival == '>' ||
                   bas_toks[*tp].ival == OP_LE ||
                   bas_toks[*tp].ival == OP_GE ||
                   bas_toks[*tp].ival == OP_NE))) {
                bas_error("Relation expected");
                return BR_ERR;
            }
            op = bas_toks[*tp].ival;
            (*tp)++;
            bas_val_init(&e1);
            bas_expr(tp, &e1);
            if (bas_errmsg)
                return BR_ERR;
            r1 = bas_cmp_val(&s->value, &e1);
            bas_val_free(&e1);
            if (r1 == 2) {
                bas_error("Type mismatch");
                return BR_ERR;
            }
            match = bas_case_is(r1, op);
        } else {
            bas_val_init(&e1);
            bas_expr(tp, &e1);
            if (bas_errmsg)
                return BR_ERR;
            if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
                bas_toks[*tp].ival == KW_TO) {
                (*tp)++;
                bas_val_init(&e2);
                bas_expr(tp, &e2);
                if (bas_errmsg) {
                    bas_val_free(&e1);
                    return BR_ERR;
                }
                r1 = bas_cmp_val(&s->value, &e1);
                r2 = bas_cmp_val(&s->value, &e2);
                bas_val_free(&e1);
                bas_val_free(&e2);
                if (r1 == 2 || r2 == 2) {
                    bas_error("Type mismatch");
                    return BR_ERR;
                }
                match = (r1 >= 0 && r2 <= 0);
            } else {
                r1 = bas_cmp_val(&s->value, &e1);
                bas_val_free(&e1);
                if (r1 == 2) {
                    bas_error("Type mismatch");
                    return BR_ERR;
                }
                match = (r1 == 0);
            }
        }
        if (match)
            break;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        break;
    }
    if (match) {
        s->matched = 1;
        /* a match in the middle of CASE 1, 3, 5: skip the rest of the list */
        while (*tp < bas_ntoks && bas_toks[*tp].kind != TK_EOL &&
               !bas_tok_isop(*tp, ':'))
            (*tp)++;
        return BR_CONT;
    }
    if (bas_scan(bas_pc, *tp, targets, 2, opens, 1, closes, 1, &L, &P)) {
        bas_error("SELECT without END SELECT");
        return BR_ERR;
    }
    return bas_jump(L, P);
}

static int bas_st_goto(int *tp)
{
    int idx;

    (*tp)++;
    if (!bas_jumpnum(tp, &idx))
        return BR_ERR;
    return bas_jump(idx, 0);
}

static int bas_st_gosub(int *tp)
{
    int idx, rl, rp;

    (*tp)++;
    bas_after(bas_pc, *tp, &rl, &rp);
    if (bas_ngos >= BAS_STACK) {
        bas_error("Too many nested GOSUB");
        return BR_ERR;
    }
    bas_gos[bas_ngos][0] = rl;
    bas_gos[bas_ngos][1] = rp;
    bas_ngos++;
    if (!bas_jumpnum(tp, &idx))
        return BR_ERR;
    return bas_jump(idx, 0);
}

static int bas_st_return(int *tp)
{
    int idx;

    (*tp)++;
    if (*tp < bas_ntoks && bas_toks[*tp].kind != TK_EOL &&
        !bas_tok_isop(*tp, ':')) {
        if (!bas_jumpnum(tp, &idx))
            return BR_ERR;
        return bas_jump(idx, 0);
    }
    if (bas_ngos == 0) {
        bas_error("RETURN without GOSUB");
        return BR_ERR;
    }
    bas_ngos--;
    return bas_jump(bas_gos[bas_ngos][0], bas_gos[bas_ngos][1]);
}

static int bas_st_dim(int *tp)
{
    struct basic_var *v;
    struct bas_val e;
    int lo, hi;

    (*tp)++;
    for (;;) {
        if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID)) {
            bas_error("Syntax error");
            return BR_ERR;
        }
        if (bas_var_find(bas_toks[*tp].name) != NULL) {
            bas_error("Duplicate definition");
            return BR_ERR;
        }
        v = bas_var_get(bas_toks[*tp].name);
        if (v == NULL)
            return BR_ERR;
        (*tp)++;
        if (bas_tok_isop(*tp, '(')) {
            (*tp)++;
            bas_val_init(&e);
            bas_expr(tp, &e);
            if (bas_errmsg)
                return BR_ERR;
            if (!bas_isnum(&e)) {
                bas_error("Type mismatch");
                return BR_ERR;
            }
            lo = 0;                     /* DIM A(n) is 0 TO n */
            hi = (int)e.f;
            if (*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW &&
                bas_toks[*tp].ival == KW_TO) {
                lo = hi;
                (*tp)++;
                bas_val_init(&e);
                bas_expr(tp, &e);
                if (bas_errmsg)
                    return BR_ERR;
                if (!bas_isnum(&e)) {
                    bas_error("Type mismatch");
                    return BR_ERR;
                }
                hi = (int)e.f;
            }
            if (bas_tok_isop(*tp, ',')) {
                bas_error("Only one dimension for now");
                return BR_ERR;
            }
            if (!bas_expect(tp, ')'))
                return BR_ERR;
            if (!bas_array_make(v, lo, hi))
                return BR_ERR;
        }
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        return BR_CONT;
    }
}

static int bas_st_def(int *tp, int type)
{
    int a, b, i;

    (*tp)++;                    /* DEFINT / DEFSNG / DEFDBL / DEFSTR */
    for (;;) {
        if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID &&
              bas_toks[*tp].name[1] == '\0')) {
            bas_error("Letter expected");
            return BR_ERR;
        }
        a = bas_toks[*tp].name[0] - 'A';
        (*tp)++;
        b = a;
        if (bas_tok_isop(*tp, '-')) {
            (*tp)++;
            if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID &&
                  bas_toks[*tp].name[1] == '\0')) {
                bas_error("Letter expected");
                return BR_ERR;
            }
            b = bas_toks[*tp].name[0] - 'A';
            (*tp)++;
        }
        if (a < 0 || a > 25 || b < 0 || b > 25) {
            bas_error("Letter expected");
            return BR_ERR;
        }
        if (b < a) {
            int c;
            c = a;
            a = b;
            b = c;
        }
        for (i = a; i <= b; i++)
            bas_deftype[i] = type;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        return BR_CONT;
    }
}

static int bas_st_randomize(int *tp)
{
    struct bas_val e;

    (*tp)++;
    if (*tp < bas_ntoks && bas_toks[*tp].kind != TK_EOL &&
        !bas_tok_isop(*tp, ':')) {
        bas_val_init(&e);
        bas_expr(tp, &e);
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&e)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        bas_seed = (int)e.f;
    } else
        bas_seed = kbd_frame_counter() - bas_frame0;
    return BR_CONT;
}

static int bas_st_cls(int *tp)
{
    (*tp)++;
    if (gfx_touched)
        gfx_cls();              /* the colours and the picture, too */
    else {
        v32term_clear();
        v32term_goto(0, 0);
    }
    bas_col = 0;
    bas_row = 0;
    return BR_CONT;
}

/* CONST name = expr[, name = expr ...]: a name that cannot be assigned to afterwards. A name with
 * no suffix takes the type of its value (CONST GREETING = "hi" is a string). */
static int bas_st_const(int *tp)
{
    struct basic_var *v;
    struct bas_val e;
    char *name;
    int c;

    (*tp)++;
    for (;;) {
        if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID)) {
            bas_error("Syntax error");
            return BR_ERR;
        }
        name = bas_toks[*tp].name;
        v = bas_tok_var(*tp, 1);
        if (v == NULL)
            return BR_ERR;
        if (v->is_const || v->is_array) {
            bas_error("Duplicate definition");
            return BR_ERR;
        }
        (*tp)++;
        if (!bas_expect(tp, '='))
            return BR_ERR;
        bas_val_init(&e);
        bas_expr(tp, &e);
        if (bas_errmsg)
            return BR_ERR;
        c = name[slen(name) - 1];
        if (e.type == BT_STR && !(c == '%' || c == '&' || c == '!' || c == '#' || c == '$'))
            v->type = BT_STR;
        bas_assign(v, 0, 0, &e);
        bas_val_free(&e);
        if (bas_errmsg)
            return BR_ERR;
        v->is_const = 1;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        return BR_CONT;
    }
}

/* SLEEP [seconds]: wait that long, or for a key press (0 or no argument: until one) */
static int bas_st_sleep(int *tp)
{
    struct bas_val e;
    int end = 0, secs = 0;

    (*tp)++;
    if (*tp < bas_ntoks && bas_toks[*tp].kind != TK_EOL &&
        !bas_tok_isop(*tp, ':') && bas_toks[*tp].kind != TK_EOL) {
        bas_val_init(&e);
        bas_expr(tp, &e);
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&e)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        if (e.f < 0 || e.f > 32767) {
            bas_error("Illegal function call");
            return BR_ERR;
        }
        secs = (int)e.f;
    }
    v32term_flush();
    if (secs == 0) {
        dos_raw_key();
        return BR_CONT;
    }
    end = kbd_frame_counter() + secs * 60;
    while (kbd_frame_counter() < end) {
        v32term_frame();
        if (os->breakhit()) {
            bas_error("Break");
            return BR_ERR;
        }
        if (os->keyhit() >= 0)
            break;
    }
    return BR_CONT;
}

/* MID$(a$, start[, len]) = b$: overwrite part of a$ in place, never changing its length */
static int bas_st_mids(int *tp)
{
    struct basic_var *v;
    struct bas_val e, b;
    char **tgt;
    int hasidx, idx, start, len = 32000, i, n;

    (*tp)++;
    if (!bas_expect(tp, '('))
        return BR_ERR;
    if (!bas_lvalue(tp, &v, &hasidx, &idx))
        return BR_ERR;
    if (v->type != BT_STR) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    if (!bas_expect(tp, ','))
        return BR_ERR;
    bas_val_init(&e);
    bas_expr(tp, &e);
    if (bas_errmsg)
        return BR_ERR;
    if (!bas_isnum(&e)) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    start = (int)e.f;
    if (bas_tok_isop(*tp, ',')) {
        (*tp)++;
        bas_val_init(&e);
        bas_expr(tp, &e);
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&e)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        len = (int)e.f;
    }
    if (!bas_expect(tp, ')') || !bas_expect(tp, '='))
        return BR_ERR;
    bas_val_init(&b);
    bas_expr(tp, &b);
    if (bas_errmsg)
        return BR_ERR;
    if (b.type != BT_STR) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    if (hasidx) {
        i = bas_idx(v, idx);
        if (i < 0) {
            bas_val_free(&b);
            return BR_ERR;
        }
        tgt = &v->sa[i];
    } else
        tgt = &v->s;
    n = *tgt == NULL ? 0 : slen(*tgt);
    if (start < 1 || len < 0 || start > n) {
        bas_error("Illegal function call");
        bas_val_free(&b);
        return BR_ERR;
    }
    for (i = 0; i < len && b.s[i] != '\0' && start - 1 + i < n; i++)
        (*tgt)[start - 1 + i] = b.s[i];
    bas_val_free(&b);
    return BR_CONT;
}

/* The next DATA item into buf (a quoted one without its quotes): 1, or 0 when the DATA is used up.
 * An item is up to the next comma; blanks around it are not part of it. */
static int bas_data_next(char *buf, int *quoted)
{
    char *t;
    int i, n;

    for (;;) {
        if (bas_dline >= bas_nlines)
            return 0;
        t = bas_data_text(bas_lines[bas_dline].text);
        if (t == NULL) {
            bas_dline++;
            bas_dpos = -1;
            continue;
        }
        if (bas_dpos < 0)
            bas_dpos = 0;
        i = bas_dpos;
        n = 0;
        while (t[i] == ' ' || t[i] == '\t')
            i++;
        *quoted = 0;
        if (t[i] == '"') {
            *quoted = 1;
            i++;
            while (t[i] != '\0' && t[i] != '"' && n < BAS_LINE_MAX - 1)
                buf[n++] = t[i++];
            if (t[i] == '"')
                i++;
            while (t[i] != '\0' && t[i] != ',') {
                if (t[i] == '\'') {
                    while (t[i] != '\0')
                        i++;
                    break;
                }
                i++;
            }
        } else {
            while (t[i] != '\0' && t[i] != ',' && t[i] != '\'' && n < BAS_LINE_MAX - 1)
                buf[n++] = t[i++];
            while (n > 0 && (buf[n - 1] == ' ' || buf[n - 1] == '\t'))
                n--;
            if (t[i] == '\'')
                while (t[i] != '\0')
                    i++;
        }
        buf[n] = '\0';
        if (t[i] == ',')
            bas_dpos = i + 1;
        else {
            bas_dline++;                /* that was the last item of the line */
            bas_dpos = -1;
        }
        return 1;
    }
}

static int bas_st_read(int *tp)
{
    char buf[BAS_LINE_MAX];
    struct basic_var *v;
    int hasidx, idx, quoted;

    (*tp)++;
    for (;;) {
        if (!bas_lvalue(tp, &v, &hasidx, &idx))
            return BR_ERR;
        if (!bas_data_next(buf, &quoted)) {
            bas_error("Out of DATA");
            return BR_ERR;
        }
        if (!bas_assign_item(v, hasidx, idx, buf, quoted))
            return BR_ERR;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            continue;
        }
        return BR_CONT;
    }
}

/* RESTORE [line]: READ starts again at the first DATA line (at or after the given one) */
static int bas_st_restore(int *tp)
{
    struct bas_val e;
    int i = 0;

    (*tp)++;
    if (*tp < bas_ntoks && bas_toks[*tp].kind != TK_EOL && !bas_tok_isop(*tp, ':')) {
        bas_val_init(&e);
        bas_expr(tp, &e);
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&e)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        i = bas_find_line((int)e.f);
        if (i < 0) {
            bas_error("Undefined line number");
            return BR_ERR;
        }
    }
    bas_dline = i;
    bas_dpos = -1;
    return BR_CONT;
}

static int bas_st_locate(int *tp)
{
    struct bas_val e;
    int row, col;

    (*tp)++;
    bas_val_init(&e);
    bas_expr(tp, &e);
    if (bas_errmsg)
        return BR_ERR;
    if (!bas_isnum(&e)) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    row = (int)e.f;
    col = bas_col + 1;
    if (bas_tok_isop(*tp, ',')) {
        (*tp)++;
        bas_val_init(&e);
        bas_expr(tp, &e);
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_isnum(&e)) {
            bas_error("Type mismatch");
            return BR_ERR;
        }
        col = (int)e.f;
    }
    if (row < 1 || row > V32TERM_ROWS || col < 1 || col > V32TERM_COLS) {
        bas_error("Illegal function call");
        return BR_ERR;
    }
    v32term_goto(row - 1, col - 1);
    bas_row = row - 1;
    bas_col = col - 1;
    return BR_CONT;
}

static int bas_st_swap(int *tp)
{
    struct basic_var *v1, *v2;
    int h1, h2, i1, i2, p1, p2;
    float f1, f2;
    char *s, **ta, **tb;

    (*tp)++;
    if (!bas_lvalue(tp, &v1, &h1, &i1))
        return BR_ERR;
    if (!bas_expect(tp, ','))
        return BR_ERR;
    if (!bas_lvalue(tp, &v2, &h2, &i2))
        return BR_ERR;
    if (v1->type != v2->type) {
        bas_error("Type mismatch");
        return BR_ERR;
    }
    p1 = 0;
    if (h1) {
        p1 = bas_idx(v1, i1);
        if (p1 < 0)
            return BR_ERR;
    }
    p2 = 0;
    if (h2) {
        p2 = bas_idx(v2, i2);
        if (p2 < 0)
            return BR_ERR;
    }
    if (v1->type == BT_STR) {
        /* strings: swap the pointers themselves; each slot owns its
         * string, so nothing is copied and nothing is freed while
         * another value still points into it */
        ta = h1 ? &v1->sa[p1] : &v1->s;
        tb = h2 ? &v2->sa[p2] : &v2->s;
        s = *ta;
        *ta = *tb;
        *tb = s;
        return BR_CONT;
    }
    /* numbers: swap the stored values (as float, never truncated) */
    f1 = h1 ? v1->fa[p1] : v1->f;
    f2 = h2 ? v2->fa[p2] : v2->f;
    if (h1)
        v1->fa[p1] = (v1->type == BT_INT) ? bas_round(f2) : f2;
    else
        v1->f = (v1->type == BT_INT) ? bas_round(f2) : f2;
    if (h2)
        v2->fa[p2] = (v2->type == BT_INT) ? bas_round(f1) : f1;
    else
        v2->f = (v2->type == BT_INT) ? bas_round(f1) : f1;
    return BR_CONT;
}

static int bas_st_exit(int *tp)
{
    int rl, rp, L, P, k;
    int targets[1], opens[1], closes[1];

    (*tp)++;
    if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_KW)) {
        bas_error("Syntax error");
        return BR_ERR;
    }
    k = bas_toks[*tp].ival;
    (*tp)++;
    if (k != KW_DO && k != KW_FOR) {
        bas_error("EXIT DO or EXIT FOR");   /* EXIT SUB comes later */
        return BR_ERR;
    }
    bas_after(bas_pc, *tp, &rl, &rp);
    if (k == KW_DO) {
        if (bas_ndo == 0) {
            bas_error("EXIT DO without DO");
            return BR_ERR;
        }
        bas_ndo--;
        targets[0] = BC_LOOP;
        opens[0] = BC_DO;
        closes[0] = BC_LOOP;
    } else {
        if (bas_nfor == 0) {
            bas_error("EXIT FOR without FOR");
            return BR_ERR;
        }
        bas_nfor--;
        targets[0] = BC_NEXT;
        opens[0] = BC_FOR;
        closes[0] = BC_NEXT;
    }
    if (bas_scan(rl, rp, targets, 1, opens, 1, closes, 1, &L, &P)) {
        bas_error(k == KW_DO ? "DO without LOOP" : "FOR without NEXT");
        return BR_ERR;
    }
    bas_after(L, P, &rl, &rp);
    return bas_jump(rl, rp);
}

#include "basgfx.h"

static int bas_exec_stmt(int *tp)
{
    int k;

    if (*tp >= bas_ntoks)
        return BR_LINE;
    if (bas_tok_isop(*tp, ':')) {
        (*tp)++;
        return BR_CONT;
    }
    if (bas_toks[*tp].kind == TK_ID)
        return bas_st_assign(tp);
    if (bas_toks[*tp].kind != TK_KW) {
        bas_error("Syntax error");
        return BR_ERR;
    }
    k = bas_toks[*tp].ival;
    if (k == KW_LINE && *tp + 1 < bas_ntoks && bas_toks[*tp + 1].kind == TK_KW &&
        bas_toks[*tp + 1].ival == KW_INPUT)
        return bas_st_lineinput(tp);
    switch (k) {
    case KW_SCREEN:
    case KW_COLOR:
    case KW_PALETTE:
    case KW_PSET:
    case KW_LINE:
    case KW_CIRCLE:
    case KW_PAINT:
    case KW_GET:
    case KW_PUT:
    case KW_PLAY:
    case KW_SOUND:
    case KW_BEEP:
        return bas_st_gfx(tp, k);
    case KW_PRINT:
        return bas_st_print(tp);
    case KW_INPUT:
        return bas_st_input(tp);
    case KW_IF:
        return bas_st_if(tp);
    case KW_ELSEIF:
        return bas_st_elseif(tp);
    case KW_ELSE:
        return bas_st_else(tp);
    case KW_END:
        return bas_st_end(tp);
    case KW_FOR:
        return bas_st_for(tp);
    case KW_NEXT:
        return bas_st_next(tp);
    case KW_WHILE:
        return bas_st_while(tp);
    case KW_WEND:
        return bas_st_wend(tp);
    case KW_DO:
        return bas_st_do(tp);
    case KW_LOOP:
        return bas_st_loop(tp);
    case KW_SELECT:
        return bas_st_select(tp);
    case KW_CASE:
        return bas_st_case(tp);
    case KW_GOTO:
        return bas_st_goto(tp);
    case KW_GOSUB:
        return bas_st_gosub(tp);
    case KW_RETURN:
        return bas_st_return(tp);
    case KW_DIM:
        return bas_st_dim(tp);
    case KW_DEFINT:
        return bas_st_def(tp, BT_INT);
    case KW_DEFSNG:
        return bas_st_def(tp, BT_FLT);
    case KW_DEFDBL:
        return bas_st_def(tp, BT_FLT);
    case KW_DEFSTR:
        return bas_st_def(tp, BT_STR);
    case KW_RANDOMIZE:
        return bas_st_randomize(tp);
    case KW_CLS:
        return bas_st_cls(tp);
    case KW_LOCATE:
        return bas_st_locate(tp);
    case KW_SWAP:
        return bas_st_swap(tp);
    case KW_EXIT:
        return bas_st_exit(tp);
    case KW_LET:
        (*tp)++;
        if (!(*tp < bas_ntoks && bas_toks[*tp].kind == TK_ID)) {
            bas_error("Syntax error");
            return BR_ERR;
        }
        return bas_st_assign(tp);
    case KW_CONST:
        return bas_st_const(tp);
    case KW_OPEN:
        return bas_st_open(tp);
    case KW_CLOSE:
        return bas_st_close(tp);
    case KW_WRITE:
        return bas_st_write(tp);
    case KW_DATA:
        return BR_LINE;                 /* only READ looks at it */
    case KW_READ:
        return bas_st_read(tp);
    case KW_RESTORE:
        return bas_st_restore(tp);
    case KW_SLEEP:
        return bas_st_sleep(tp);
    case KW_VSYNC:                      /* show the frame, wait for the next one (v32basic's VSYNC) */
        (*tp)++;
        v32term_frame();
        if (os->breakhit()) {
            bas_error("Break");
            return BR_ERR;
        }
        return BR_CONT;
    case KW_MIDS:
        return bas_st_mids(tp);
    case KW_STOP:
        bas_outs("\nStopped\n");
        v32term_flush();
        return BR_END;
    default:
        bas_error("Syntax error");
        return BR_ERR;
    }
}

static int bas_exec_list(int pos)
{
    int r, tp;

    tp = pos;
    for (;;) {
        if (bas_errmsg)
            return BR_ERR;
        if (tp >= bas_ntoks || bas_toks[tp].kind == TK_EOL)
            return BR_LINE;
        r = bas_exec_stmt(&tp);
        if (r != BR_CONT)
            return r;
    }
}

/* ---- the run, the loader, cleanup ------------------------------------------- */

static void bas_run(void)
{
    char nbuf[24];
    int r, start, kbd_on, i;

    bas_pc = 0;
    bas_frame0 = kbd_frame_counter();
    for (i = 0; i < 8; i++)
        bas_strig_at[i] = 0;
    start = 0;
    kbd_on = kbd_connected();
    for (;;) {
        if (bas_errmsg)
            break;
        if (bas_pc >= bas_nlines)
            break;
        /* The v32kbd device offers one key event per frame and must be read
         * every frame or events are lost. A program that polls INKEY$ only
         * between long stretches of work (a game's animation) would miss
         * keys, so the device is read here, between lines: kbd_update()
         * does nothing when the frame was already read. */
        snd_pump();                     /* the music goes on between lines */
        if (kbd_on) {
            kbd_update();
            if (os->breakhit()) {           /* Ctrl-C */
                bas_error("Break");
                break;
            }
        }
        bas_lex(bas_pc);
        r = bas_exec_list(start);
        start = 0;
        if (r == BR_LINE)
            bas_pc++;
        else if (r == BR_JUMP) {
            bas_pc = bas_jline;
            start = bas_jpos;
        } else
            break;                          /* BR_END or BR_ERR */
    }
    if (bas_errmsg != NULL) {
        bas_outs("\nBASIC error: ");
        bas_outs(bas_errmsg);
        if (bas_eline >= 0 && bas_eline < bas_nlines &&
            bas_lines[bas_eline].num >= 0) {
            bas_outs(" in line ");
            bas_itoa(bas_lines[bas_eline].num, nbuf, 0);
            bas_outs(nbuf);
        }
        bas_outc('\n');
        v32term_flush();
    }
}

static void bas_cleanup(void)
{
    int i, j;

    if (bas_text != NULL)
        free(bas_text);
    bas_text = NULL;
    for (i = 0; i < bas_nlines; i++)
        if (bas_lines[i].toks != NULL) {
            free(bas_lines[i].toks);
            bas_lines[i].toks = NULL;
        }
    bas_cache_words = 0;
    bas_toks = bas_lx_toks;
    bas_ntoks = 0;
    bas_nlines = 0;
    for (i = 0; i < bas_nvars; i++) {
        if (bas_vars[i].is_array) {
            if (bas_vars[i].type == BT_STR) {
                for (j = bas_vars[i].lo; j <= bas_vars[i].hi; j++)
                    if (bas_vars[i].sa[j - bas_vars[i].lo] != NULL)
                        free(bas_vars[i].sa[j - bas_vars[i].lo]);
                free(bas_vars[i].sa);
            } else
                free(bas_vars[i].fa);
        } else if (bas_vars[i].s != NULL)
            free(bas_vars[i].s);
    }
    bas_nvars = 0;
    for (i = 0; i < 26; i++)
        bas_deftype[i] = BT_FLT;
    bas_nfor = 0;
    bas_nwh = 0;
    bas_ndo = 0;
    bas_ngos = 0;
    bas_nif = 0;
    bas_nsel = 0;
    for (i = 1; i <= BAS_MAX_FILES; i++)    /* a file still open at the end is closed, and written */
        bas_file_close(i);
    bas_ofile = 0;
    bas_dline = 0;
    bas_dpos = -1;
    bas_errmsg = NULL;
    bas_eline = -1;
    bas_col = 0;
    bas_row = 0;
}

/* Load a program from any device. 1 ok, 0 with a message printed. */
static int bas_load(char *path)
{
    char *block, *p, *q, *s;
    int h, size, i, c, k, num;

    bas_cleanup();
    h = dos_fopen(path, 0);
    if (h < 0) {
        os->print_error();
        return 0;
    }
    size = os->fsize(h);
    if (size > 262144) {
        printf("Program too large\n");
        dos_fclose(h);
        return 0;
    }
    block = (char *)malloc(size + 1);
    if (block == NULL) {
        printf("Not enough memory\n");
        dos_fclose(h);
        return 0;
    }
    i = 0;
    while (i < size) {
        c = dos_fgetc(h);
        if (c < 0)
            break;
        block[i] = (char)(c & 255);
        i++;
    }
    dos_fclose(h);
    block[i] = '\0';

    bas_nlines = 0;
    p = block;
    while (*p != '\0') {
        q = p;
        while (*q != '\0' && *q != '\n' && *q != '\r')
            q++;
        c = *q;
        *q = '\0';
        if (c == '\r' && *(q + 1) == '\n')
            q++;
        else if (c == '\n' && *(q + 1) == '\r')
            q++;
        s = p;
        p = (c == '\0') ? q : q + 1;

        while (*s == ' ' || *s == '\t')
            s++;
        num = -1;
        k = 0;
        while (s[k] >= '0' && s[k] <= '9') {
            num = (num < 0 ? 0 : num) * 10 + (s[k] - '0');
            k++;
        }
        if (k > 0) {
            if (s[k] == '\0' || s[k] == ' ' || s[k] == '\t') {
                s = s + k;
                while (*s == ' ' || *s == '\t')
                    s++;
            } else
                num = -1;               /* digits ran into a name */
        }
        if (*s == '\0')
            continue;                   /* blank, or just a number */
        if (slen(s) >= BAS_LINE_MAX) {
            printf("Line too long in the program\n");
            free(block);
            return 0;
        }
        if (bas_nlines >= BAS_MAX_LINES) {
            printf("Too many lines in the program\n");
            free(block);
            return 0;
        }
        bas_lines[bas_nlines].num = num;
        bas_lines[bas_nlines].text = s;
        bas_lines[bas_nlines].toks = NULL;
        bas_lines[bas_nlines].ntoks = 0;
        bas_nlines++;
    }
    bas_text = block;
    return 1;
}

/* the BASIC command: run a program from any device */

void main(void)
{
    char *tail = os->args;

    if (tail[0] == '\0') {
        printf("Usage:  BASIC file.BAS\n");
        os->set_errorlevel(1);
        return;
    }
    bas_kw_index();
    if (!bas_load(tail)) {
        os->set_errorlevel(1);
        return;
    }
    os->set_pump(snd_pump);             /* the music goes on while the program waits for a key */
    snd_stop();
    bas_run();
    if (bas_errmsg != NULL)
        os->set_errorlevel(1);          /* the program stopped on an error */
    snd_stop();
    os->set_pump(0);
    bas_cleanup();
    if (gfx_touched && gfx_mode == 9) {
        /* the picture stays up until a key is pressed, as in QBasic */
        v32term_text(V32TERM_ROWS - 1, 0, "Press any key to continue",
                     V32TERM_INK(15));
        v32term_flush();
        dos_raw_key();
    }
    gfx_exit();
    v32term_attr(0);
    if (bas_col != 0)
        v32term_putc('\n');
    v32term_flush();
}
