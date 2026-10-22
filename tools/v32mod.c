/* ****************************************************************************
 *  v32mod.c -- build a V32DOS module: a driver or program that is loaded
 *  from a file at run time. A host tool (plain C, any compiler).
 *
 *    v32mod [-d | -p | -b] [-I dir] [-w workdir] [-O] [-o file.mod]
 *           [-c name file.h] source.c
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
 *      -O  run v32opt -O3 on the generated assembly (needs v32opt in PATH)
 *      -o  the module file (default: the source name with .mod)
 *      -c  also write a C header with the module's bytes as a string literal
 *          `char *name` (five printable characters to a word) and
 *          `#define NAME_SIZE`, for baking a module into the cartridge as one
 *          of its files (mod/build.sh does)
 *
 *  A Vircon32 code address is absolute, so code can only be moved if it is
 *  told which of its words are addresses. The Vircon32 compiler does not say,
 *  and the instruction set has fixed-length instructions with a full extra
 *  word for every immediate, so the way to know is to ask it three times
 *  and compare:
 *
 *    A  the module as it is
 *    B  the same, with PADDING words in front of the assembly: every CODE
 *       address (0x20000000 + word) is larger by the padding
 *    C  the same, with a PADDING array of globals at the front of the
 *       source: every GLOBAL address (a RAM address from 0 up) is larger
 *       by its size
 *
 *  A word is a code relocation if B has it larger by exactly the padding
 *  (and it is a code address); a data relocation if C has it larger by
 *  exactly the array's size; every other word must be the same in all three,
 *  or the tool stops: nothing is guessed. The module's DATA size comes from a
 *  sentinel global that is appended last.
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
#define PAD_CODE       7        /* words of padding in front of the assembly */
#define PAD_DATA       16       /* words of padding in front of the globals */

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

/* build one variant: its source, through the three tools, to its words */
static u32 *build(const char *work, const char *tag, const char *prefix_src,
                  const char *src, const char *prefix_asm, const char *incs,
                  int opt, int *count)
{
    char path[2400], cmd[9000], *asmtext;
    long n;

    snprintf(path, sizeof path, "%s/%s.c", work, tag);
    spit(path, prefix_src, src);
    snprintf(cmd, sizeof cmd,
             "v32c --no-build-scripts%s -o %s/%s_v.c %s/%s.c >%s/%s.log 2>&1",
             incs, work, tag, work, tag, work, tag);
    run("v32c", cmd);
    snprintf(cmd, sizeof cmd, "compile %s/%s_v.c -o %s/%s.asm >>%s/%s.log 2>&1",
             work, tag, work, tag, work, tag);
    run("compile", cmd);
    if (opt) {
        snprintf(cmd, sizeof cmd, "v32opt -O3 %s/%s.asm -o %s/%s_o.asm >>%s/%s.log 2>&1",
                 work, tag, work, tag, work, tag);
        run("v32opt", cmd);
        snprintf(cmd, sizeof cmd, "mv %s/%s_o.asm %s/%s.asm", work, tag, work, tag);
        run("mv", cmd);
    }
    snprintf(path, sizeof path, "%s/%s.asm", work, tag);
    asmtext = slurp(path, &n);
    spit(path, prefix_asm, asmtext);
    free(asmtext);
    snprintf(cmd, sizeof cmd, "assemble %s/%s.asm -o %s/%s.vbin >>%s/%s.log 2>&1",
             work, tag, work, tag, work, tag);
    run("assemble", cmd);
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
    p = strstr(t, "%define global___v32mod_end ");
    if (!p)
        die("the data sentinel is missing from %s (is main() kept?)", path);
    g = atoi(p + strlen("%define global___v32mod_end ")) + 1;
    /* The loader stores the API table at the module's data word 0, where dosmod.h puts `os`.
     * v32c++ lays its own hidden arrays out before the program's globals (a string literal that
     * holds a control code: "\b"), which moves `os` and breaks that silently. */
    p = strstr(t, "%define global_os ");
    if (p && atoi(p + strlen("%define global_os ")) != 0)
        die("`os` is not the first global of %s: a string literal with a control code in it (such as \"\\b\") "
            "made v32c++ put a hidden array before it; write the characters with os->putc", path);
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
    int kind = 1, opt = 0, i, na, nb, nc, g, ncode = 0, ndata = 0;
    int *cr, *dr;
    char *text, *pad, *sentinel_src;
    u32 *A, *B, *C, sum = 0;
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
            opt = 1;
        else if (!strcmp(argv[i], "-I") && i + 1 < argc) {
            snprintf(tmp, sizeof tmp, " -I %s", argv[++i]);
            snprintf(incs + strlen(incs), sizeof incs - strlen(incs), "%s", tmp);
        } else if (!strcmp(argv[i], "-w") && i + 1 < argc)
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
                        "[-o file.mod] [-c name file.h] source.c\n");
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

    text = slurp(src, &len);
    sentinel_src = (char *)malloc((size_t)len + 64);
    sprintf(sentinel_src, "%s\nint __v32mod_end;\n", text);
    pad = (char *)malloc(64);
    sprintf(pad, "int __v32mod_pad[%d];\n", PAD_DATA);
    {
        char zeros[PAD_CODE * 16 + 1] = "";
        for (i = 0; i < PAD_CODE; i++)
            strcat(zeros, "  integer 0\n");
        A = build(work, "A", "", sentinel_src, "", incs, opt, &na);
        B = build(work, "B", "", sentinel_src, zeros, incs, opt, &nb);
        C = build(work, "C", pad, sentinel_src, "", incs, opt, &nc);
    }
    if (nb != na + PAD_CODE || nc != na)
        die("the variants differ in size (%s): not a plain module", src);
    g = data_words(work);

    cr = (int *)malloc(sizeof(int) * (size_t)na);
    dr = (int *)malloc(sizeof(int) * (size_t)na);
    for (i = 0; i < na; i++) {
        if (A[i] >= CODE_BASE && B[i + PAD_CODE] - A[i] == PAD_CODE && C[i] == A[i])
            cr[ncode++] = i;
        else if (C[i] - A[i] == PAD_DATA && B[i + PAD_CODE] == A[i])
            dr[ndata++] = i;
        else if (B[i + PAD_CODE] != A[i] || C[i] != A[i]) {
            fprintf(stderr, "v32mod: word %d is neither an address nor constant "
                            "(A=%08x B=%08x C=%08x)\n", i, A[i], B[i + PAD_CODE], C[i]);
            return 1;
        }
    }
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
