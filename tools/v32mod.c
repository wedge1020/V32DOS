#define _GNU_SOURCE
/* ****************************************************************************
 *  v32mod.c -- build a V32DOS module: a driver or program that is loaded
 *  from a file at run time. A host tool (plain C, any compiler).
 *
 *    v32mod [-d | -p | -b] [-I dir] [-w workdir] [-O] [-o file.mod]
 *           [-c name file.h] source.c      (or -A file.asm instead of source.c)
 *
 *      -d  the module is a DRIVER: its main() registers it and returns, and
 *          it stays resident (the default)
 *      -p  the module is a PROGRAM: a command; its memory is freed when
 *          main() returns
 *      -b  the module is a BOOT IMAGE: it runs on its own, from the memory
 *          card's boot sector, with no V32DOS beneath it (no `os`, no
 *          dosmod.h; the SYS command installs it). API version field 0.
 *      -I  add a directory to the include path (the source's own is always
 *          searched, so "dosmod.h" is found next to it)
 *      -w  where the intermediate files go (default: <output>.work)
 *      -O[LEVEL]  run v32opt on the generated assembly (LEVEL 1, 2, 3 or s; -O alone is -O3; needs v32opt in PATH)
 *      -o  the module file (default: the source name with .mod)
 *      -A file.asm  do not compile: pack this assembly, already written by v32cc --pic-data
 *          --data-base 0 (any number of C files with the hosted libc, as mod/buildcc.sh
 *          builds CC.COM); the data size comes from file.asm.sym (v32cc -g: the end of the
 *          last RAM variable) since a sentinel cannot be placed after the library's globals.
 *          `os` must still be data word 0. No source.c is given then.
 *      -c  also write a C header with the module's bytes as a string literal
 *          `char *name` (five printable characters to a word) and
 *          `#define NAME_SIZE`, for baking a module into the cartridge as one
 *          of its files (mod/build.sh does)
 *
 *  A Vircon32 code address is absolute, so code can only be moved if it is
 *  told which of its words are addresses. The module is compiled ONCE with
 *  v32cc --pic-data, which writes every global's address as __data_base+N, and
 *  `v32as -r` lists each address word with its kind: C (a branch target, a string
 *  literal, a function pointer: moves with the code) or D (a RAM address: moves
 *  with the module's data). Nothing is guessed. (Until 2026-10-25 the data
 *  addresses were found by compiling twice with the globals moved and comparing:
 *  attic/v32mod-double-compile.c.)
 *
 *  The DATA size comes from a sentinel global that is appended last.
 *
 *  The module file (all numbers 32-bit words, stored as 4 bytes, low first,
 *  so that any volume can hold it as a plain file):
 *
 *     0  magic 'V' '3' '2' 'M'          5  data words (globals)
 *     1  file format (1)                6  code relocations (count)
 *     2  kind: 1 driver, 2 program, 3 boot      7  data relocations (count)
 *     3  API version it was built for   8  checksum (sum of all that follows)
 *     4  image words (count)
 *     then the image, the code relocation indices, the data relocation indices
 *
 *  Image words 1 and 3 are the addresses of the module's global initializer
 *  and of main(): the program start section is "call init / call main / hlt".
 * ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOD_MAGIC      0x4D323356u
#define CODE_BASE      0x20000000u

typedef unsigned int u32;

static void die(const char *fmt, const char *a)
{
    fprintf(stderr, "v32mod: ");
    fprintf(stderr, fmt, a);
    fprintf(stderr, "\n");
    exit(1);
}

static char *slurp(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;

    if (!f)
        die("cannot read %s", path);
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n)
        die("cannot read %s", path);
    buf[n] = '\0';
    fclose(f);
    if (len)
        *len = n;
    return buf;
}

static void spit(const char *path, const char *a, const char *b)
{
    FILE *f = fopen(path, "wb");

    if (!f)
        die("cannot write %s", path);
    fputs(a, f);
    fputs(b, f);
    fclose(f);
}

static void run(const char *what, const char *cmd)
{
    if (system(cmd) != 0) {
        fprintf(stderr, "v32mod: %s failed:\n  %s\n", what, cmd);
        exit(1);
    }
}

/* the words of a .vbin */
static u32 *read_vbin(const char *path, int *count)
{
    long len;
    unsigned char *d = (unsigned char *)slurp(path, &len);
    int n, i;
    u32 *w;

    if (len < 12 || memcmp(d, "V32-VBIN", 8) != 0)
        die("%s is not a .vbin file", path);
    n = (int)(d[8] | d[9] << 8 | d[10] << 16 | (u32)d[11] << 24);
    if (len < 12 + 4L * n)
        die("%s is truncated", path);
    w = (u32 *)malloc(sizeof(u32) * (size_t)n);
    for (i = 0; i < n; i++)
        w[i] = (u32)d[12 + 4 * i] | (u32)d[13 + 4 * i] << 8 |
               (u32)d[14 + 4 * i] << 16 | (u32)d[15 + 4 * i] << 24;
    free(d);
    *count = n;
    return w;
}

/* build one variant: its source, through v32cc and v32as, to its words (and, for the
 * first one, the list of the words that are code addresses) */
static const char *prebuilt;    /* -A: the assembly is given */

static u32 *build(const char *work, const char *tag, int data_base, const char *src,
                  const char *incs, const char *opt, int *count, int **rel, int *nrel, int **drel, int *ndrel)
{
    char path[2400], cmd[9000], *asmtext, *p, *q;

    (void)data_base;                    /* kept for the call sites: the data base is always 0 now */
    long n;
    int *r = NULL, *dd = NULL, k = 0, kd = 0;

    if (prebuilt) {
        asmtext = slurp(prebuilt, &n);
        snprintf(path, sizeof path, "%s/%s.asm", work, tag);
        spit(path, "", asmtext);
        free(asmtext);
        opt = NULL;
        goto assembled;
    }
    snprintf(path, sizeof path, "%s/%s.c", work, tag);
    spit(path, "", src);
    /* a module is built as the stock dialect has it: the stock headers, no ISO library, the
     * null pointer 0 (V32DOS is written that way), its globals from DATA_BASE up (os is the first) */
    /* an optimized build (opt) also gives v32cc the same -O level: v32cc does not optimize, it writes the hints
     * (;@ comments, docs/HINTS.md) that v32opt uses. -Os is -O2 for v32cc; V32MOD_NOHINTS=1 leaves them out (A/B tests) */
    char hint[16] = "";
    if (opt && !getenv("V32MOD_NOHINTS"))
        snprintf(hint, sizeof hint, " -O%c", opt[2] == 's' ? '2' : opt[2]);
    snprintf(cmd, sizeof cmd,
             "v32cc --null 0 -k __v32mod_end --data-base 0 --pic-data%s%s -o %s/%s.asm %s/%s.c >%s/%s.log 2>&1",
             hint, incs, work, tag, work, tag, work, tag);
    run("v32cc", cmd);
    if (opt) {
        snprintf(cmd, sizeof cmd, "v32opt %s %s/%s.asm -o %s/%s_o.asm >>%s/%s.log 2>&1",
                 opt, work, tag, work, tag, work, tag);
        run("v32opt", cmd);
        snprintf(cmd, sizeof cmd, "mv %s/%s_o.asm %s/%s.asm", work, tag, work, tag);
        run("mv", cmd);
    }
assembled:
    /* the loader calls the global initializer (image word 1) and then main (word 3): v32cc
     * writes the first call only when there is something to initialize, so give it one */
    snprintf(path, sizeof path, "%s/%s.asm", work, tag);
    asmtext = slurp(path, &n);
    p = strstr(asmtext, "call __function_main");
    if (!p)
        die("no start section in %s (is main() there?)", path);
    if (!(strstr(asmtext, "call __global_scope_initialization") &&
          strstr(asmtext, "call __global_scope_initialization") < p)) {
        FILE *f = fopen(path, "wb");
        if (!f)
            die("cannot write %s", path);
        fwrite(asmtext, 1, (size_t)(p - asmtext), f);
        fputs("call __v32mod_noinit\n  ", f);
        fputs(p, f);
        fputs("\n__v32mod_noinit:\n  ret\n", f);
        fclose(f);
    }
    free(asmtext);
    snprintf(cmd, sizeof cmd, "v32as -r %s/%s.rel -o %s/%s.vbin %s/%s.asm >>%s/%s.log 2>&1",
             work, tag, work, tag, work, tag, work, tag);
    run("v32as", cmd);
    if (rel) {
        snprintf(path, sizeof path, "%s/%s.rel", work, tag);
        asmtext = slurp(path, &n);
        r = (int *)malloc(sizeof(int) * (size_t)(n / 4 + 2));
        dd = (int *)malloc(sizeof(int) * (size_t)(n / 4 + 2));
        for (q = asmtext; *q; ) {
            /* index,0xVALUE,C|D: v32as -r with a datasym (C: moves with the code, D: with the data) */
            char *eol = strchr(q, '\n');
            char *kind = NULL;              /* the last comma of the line (memrchr is GNU-only, so not memrchr) */
            {
                char *c;
                for (c = q; *c && c != eol; c++)
                    if (*c == ',')
                        kind = c;
            }
            if (!kind || (kind[1] != 'C' && kind[1] != 'D'))
                die("%s: the relocation list has no C/D column (v32as too old?)", path);
            if (kind[1] == 'D')
                dd[kd++] = atoi(q);
            else
                r[k++] = atoi(q);
            while (*q && *q != '\n')
                q++;
            while (*q == '\n')
                q++;
        }
        free(asmtext);
        *rel = r;
        *nrel = k;
        *drel = dd;
        *ndrel = kd;
    }
    snprintf(path, sizeof path, "%s/%s.vbin", work, tag);
    return read_vbin(path, count);
}

/* the module's data size: the sentinel's address + 1 */
static int data_words(const char *work)
{
    char path[2400], *t, *p;
    int g;

    snprintf(path, sizeof path, "%s/A.asm", work);
    t = slurp(path, NULL);
    if (prebuilt) {
        /* -A: the end of the last RAM variable, from v32cc -g's symbol file (V,name,address,words,...) */
        char spath[2400], *s, *q;
        snprintf(spath, sizeof spath, "%s.sym", prebuilt);
        s = slurp(spath, NULL);
        g = 0;
        for (q = s; *q; ) {
            if (q[0] == 'V' && q[1] == ',') {
                char *c = strchr(q + 2, ',');
                if (c) {
                    long a = strtol(c + 1, &c, 10), w = (*c == ',') ? strtol(c + 1, NULL, 10) : 1;
                    if (a + w > g)
                        g = (int)(a + w);
                }
            }
            while (*q && *q != '\n')
                q++;
            while (*q == '\n')
                q++;
        }
        free(s);
        if (g < 1)
            die("no RAM variables in %s (was it written with v32cc -g?)", spath);
    } else {
    p = strstr(t, "%define global___v32mod_end ");
    if (!p)
        die("the data sentinel is missing from %s (is main() kept?)", path);
    g = atoi(p + strlen("%define global___v32mod_end ")) + 1;
    }
    /* The loader stores the API table at the module's data word 0, where dosmod.h puts `os`.
     * A compiler that lays hidden arrays out before the program's globals would move `os` and
     * break that silently (v32c++ did, for a string literal with a control code in it). */
    p = strstr(t, "%define global_os ");
    if (p && atoi(p + strlen("%define global_os ")) != 0)
        die("`os` is not the first global of %s (dosmod.h must declare it first)", path);
    free(t);
    return g;
}

/* The API version the module is built for: DOSAPI_VERSION in the dosapi.h
 * found on the include path (the module's own directory first). */
static int api_version(const char *incs)
{
    char list[2200], path[2400], *tok, *t, *p;
    int v = 0;

    snprintf(list, sizeof list, "%s", incs);
    for (tok = strtok(list, " "); tok; tok = strtok(NULL, " ")) {
        if (!strcmp(tok, "-I"))
            continue;
        snprintf(path, sizeof path, "%s/dosapi.h", tok);
        {
            FILE *f = fopen(path, "rb");
            if (!f)
                continue;
            fclose(f);
        }
        t = slurp(path, NULL);
        p = strstr(t, "#define DOSAPI_VERSION");
        if (p)
            v = atoi(p + strlen("#define DOSAPI_VERSION"));
        free(t);
        if (v)
            return v;
    }
    return 1;
}

static void put32(FILE *f, u32 v)
{
    fputc((int)(v & 255), f);
    fputc((int)((v >> 8) & 255), f);
    fputc((int)((v >> 16) & 255), f);
    fputc((int)((v >> 24) & 255), f);
}

int main(int argc, char **argv)
{
    const char *src = NULL, *out = NULL, *work = NULL, *carr = NULL, *chdr = NULL;
    char incs[2048] = "", workbuf[1100], outbuf[1100], srcdir[1100], tmp[1200];
    const char *opt = NULL;
    int kind = 1, i, na, g, ncode = 0, ndata = 0;
    int *cr, *dr;
    char *text, *sentinel_src;
    u32 *A, sum = 0;
    long len;
    char *slash;
    FILE *f;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-d"))
            kind = 1;
        else if (!strcmp(argv[i], "-p"))
            kind = 2;
        else if (!strcmp(argv[i], "-b"))
            kind = 3;               /* a boot image: runs on its own, no API */
        else if (!strcmp(argv[i], "-O"))
            opt = "-O3";
        else if (!strncmp(argv[i], "-O", 2) && strlen(argv[i]) == 3 && strchr("123s", argv[i][2]))
            opt = argv[i];
        else if (!strcmp(argv[i], "-I") && i + 1 < argc) {
            snprintf(tmp, sizeof tmp, " -I %s", argv[++i]);
            snprintf(incs + strlen(incs), sizeof incs - strlen(incs), "%s", tmp);
        } else if (!strcmp(argv[i], "-A") && i + 1 < argc)
            prebuilt = src = argv[++i];
        else if (!strcmp(argv[i], "-w") && i + 1 < argc)
            work = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc)
            out = argv[++i];
        else if (!strcmp(argv[i], "-c") && i + 2 < argc) {
            carr = argv[++i];
            chdr = argv[++i];
        } else if (argv[i][0] != '-' && !src)
            src = argv[i];
        else
            die("bad argument: %s", argv[i]);
    }
    if (!src) {
        fprintf(stderr, "usage: v32mod [-d|-p|-b] [-I dir] [-w workdir] [-O] "
                        "[-o file.mod] [-c name file.h] source.c | -A file.asm\n");
        return 1;
    }
    if (!out) {
        snprintf(outbuf, sizeof outbuf, "%s", src);
        slash = strrchr(outbuf, '.');
        if (slash)
            *slash = '\0';
        snprintf(outbuf + strlen(outbuf), sizeof outbuf - strlen(outbuf), ".mod");
        out = outbuf;
    }
    if (!work) {
        snprintf(workbuf, sizeof workbuf, "%s.work", out);
        work = workbuf;
    }
    snprintf(srcdir, sizeof srcdir, "%s", src);
    slash = strrchr(srcdir, '/');
    if (slash)
        *slash = '\0';
    else
        strcpy(srcdir, ".");
    snprintf(tmp, sizeof tmp, " -I %s", srcdir);
    snprintf(incs + strlen(incs), sizeof incs - strlen(incs), "%s", tmp);
    snprintf(tmp, sizeof tmp, "mkdir -p %s", work);
    run("mkdir", tmp);

    if (prebuilt) {
        sentinel_src = NULL;
    } else {
    text = slurp(src, &len);
    sentinel_src = (char *)malloc((size_t)len + 64);
    sprintf(sentinel_src, "%s\nint __v32mod_end;\n", text);
    }
    /* compiled once, with --pic-data: v32as -r lists the code addresses (C) and the references to the data base (D).
     * (Before 2026-10-25 a module was compiled twice, globals PAD_DATA words apart, and the words that differed were the
     * data relocations: attic/v32mod-double-compile.c.) */
    A = build(work, "A", 0, sentinel_src, incs, opt, &na, &cr, &ncode, &dr, &ndata);
    g = data_words(work);
    for (i = 0; i < ncode; i++)
        if (cr[i] < 0 || cr[i] >= na)
            die("relocation index out of range in %s", src);
    for (i = 0; i < ndata; i++)
        if (dr[i] < 0 || dr[i] >= na)
            die("relocation index out of range in %s", src);
    /* the start section: call init / call main / hlt */
    if (na < 5 || A[1] < CODE_BASE || A[3] < CODE_BASE || ncode < 2 ||
        cr[0] != 1 || cr[1] != 3)
        die("unexpected start section in %s", src);

    for (i = 0; i < na; i++)
        sum += A[i];
    for (i = 0; i < ncode; i++)
        sum += (u32)cr[i];
    for (i = 0; i < ndata; i++)
        sum += (u32)dr[i];

    f = fopen(out, "wb");
    if (!f)
        die("cannot write %s", out);
    put32(f, MOD_MAGIC);
    put32(f, 1);
    put32(f, (u32)kind);
    put32(f, kind == 3 ? 0u : (u32)api_version(incs));
    put32(f, (u32)na);
    put32(f, (u32)g);
    put32(f, (u32)ncode);
    put32(f, (u32)ndata);
    put32(f, sum);
    for (i = 0; i < na; i++)
        put32(f, A[i]);
    for (i = 0; i < ncode; i++)
        put32(f, (u32)cr[i]);
    for (i = 0; i < ndata; i++)
        put32(f, (u32)dr[i]);
    fclose(f);
    printf("%s: %s, %d image words, %d data words, %d code + %d data relocations, "
           "%ld bytes\n", out, kind == 1 ? "driver" : kind == 2 ? "program" : "boot image", na, g, ncode,
           ndata, 4L * (9 + na + ncode + ndata));

    if (carr) {
        unsigned char *d = (unsigned char *)slurp(out, &len);
        char up[128];
        long w, k;
        int line = 0;

        for (i = 0; carr[i] && i < 120; i++)
            up[i] = (char)((carr[i] >= 'a' && carr[i] <= 'z') ? carr[i] - 32 : carr[i]);
        up[i] = '\0';
        f = fopen(chdr, "wb");
        if (!f)
            die("cannot write %s", chdr);
        /* The file as a string literal of printable characters, five to a
         * 32-bit word (base 85, like Ascii85). A plain literal is the one
         * thing the Vircon32 compiler keeps as ROM DATA: an array initializer
         * becomes code, six words or so for every element. The alphabet is
         * the characters 35..121 without '?' (a trigraph) and '\\'; V32DOS
         * decodes it when the file is opened (cart_decode in src/fs.c). */
        fprintf(f, "/* generated by v32mod from %s: do not edit */\n", src);
        fprintf(f, "#define %s_SIZE %ld\n", up, len);
        fprintf(f, "char *%s =", carr);
        for (w = 0; w < (len + 3) / 4; w++) {
            u32 v = 0, digit[5];

            for (k = 0; k < 4; k++)
                if (w * 4 + k < len)
                    v |= (u32)d[w * 4 + k] << (8 * k);
            for (k = 4; k >= 0; k--) {
                digit[k] = v % 85;
                v /= 85;
            }
            if (line == 0)
                fprintf(f, "\n    \"");
            for (k = 0; k < 5; k++) {
                int c = 35 + (int)digit[k];

                if (c >= 63)
                    c++;                    /* skip '?' */
                if (c >= 92)
                    c++;                    /* skip '\\' */
                fputc(c, f);
            }
            line += 5;
            if (line >= 80 || w == (len + 3) / 4 - 1) {
                fputc('"', f);
                line = 0;
            }
        }
        fprintf(f, ";\n");
        fclose(f);
    }
    return 0;
}
