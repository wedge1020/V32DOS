/* ****************************************************************************
 *  cc.c -- CC.COM, the C compiler on the console: the hosted compiler v32cc
 *  (toolchain/src/v32cc/src/*.c, unmodified) and its C library
 *  (toolchain/lib/libc.v32a), with this file as the glue, built as one
 *  V32DOS PROGRAM module by mod/buildcc.sh.
 *
 *    CC [options] file.c [file2.c ...] [obj.v32o ...]
 *
 *      -o FILE   the output (default: the first source's name with .COM, or
 *                .SYS with -d, in the source's directory)
 *      -c        compile each source to an object, FILE.V32O next to it, and stop (no link, no ASM). Objects and
 *                archives (.V32O, .V32A) given with the sources are linked in, in the order given
 *      -S        also keep the assembly, FILE.ASM next to the output (by
 *                default the assembly is a temporary, _CCTMP.ASM there, and
 *                is deleted)
 *      -I DIR    add a directory to the include path (repeatable)
 *      -D N[=V]  define a macro (repeatable)
 *      -d        build a DRIVER module (.SYS) instead of a program
 *      -a N      the API version the module asks for (given to ASM)
 *      -v        name the stages, with their time (frames) and the heap used
 *      -k        keep the temporaries
 *
 *  The include path: the directory of the file that includes (for "x.h"),
 *  then each -I, then the first source's directory, then C:\INC (where an
 *  install keeps dosmod.h, dosapi.h, modio.h and the compiler's stdarg.h ...).
 *  Paths may be written with \ or /, with or without a drive (M:\DIR\X.C).
 *
 *  What it does: v32cc is called (its main() is v32cc_main here) with exactly
 *  the options tools/v32mod.c uses for a module (--null 0 -k __v32mod_end
 *  --data-base 0 --pic-data, the sources' and C:\INC as -I), and the last
 *  source gets the line "int __v32mod_end;" appended (in memory: the data
 *  size sentinel v32mod appends). The assembly is kept in memory and patched
 *  as v32mod patches it (a module without global initializers gets a
 *  `call __v32mod_noinit`, the loader calls image word 1), so it is the same
 *  text that `v32mod -w DIR` leaves in DIR/A.asm. Then the compiler's memory
 *  is given back and `ASM -p -o FILE.COM FILE.ASM` (-d with -d, -a N) runs
 *  through os->exec.
 *
 *  Errors: v32cc's diagnostics are printed on the console; on a compile
 *  error nothing is written (an existing FILE.COM is not touched) and the
 *  errorlevel is 1. When ASM fails the errorlevel is 1 too; on success 0.
 *
 *  The C library inside is CC's own (nothing is shared with V32DOS): its
 *  stdout and stderr go to os->putc, its files are V32DOS files (the
 *  v32_store hooks below: whole-file load and save through os->fopen ...),
 *  its heap is one block taken from os->malloc, and exit(), _Exit(),
 *  abort() return to main() here with longjmp instead of halting.
 * ****************************************************************************/

#undef main                     /* the build names v32cc's main v32cc_main (-Dmain=v32cc_main) */
#include "dosmod.h"             /* `os`: the first global, data word 0 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <errno.h>

int v32cc_main(int argc, char **argv);

#define MAXARGS     64
#define MAXSRC      16
#define PATHLEN     (DOS_MAX_PATH + 8)
#define NAMELEN     (PATHLEN + 16)      /* a path of PATHLEN with .COM or _CCTMP.ASM added */
#define HEAP_MIN    262144      /* the least heap worth trying with (a small module needs ~180 K words) */
#define HEAP_SPARE  65536       /* left to V32DOS while compiling (file buffers, a RAM disk's growth ...) */
#define HEAP_MARK   0x5A3C5A3C  /* -v: the high-water mark is found by filling the heap with this */

static jmp_buf cc_jump;
static int cc_jump_set;
static int cc_status;
static void (*exit_fns[32])(void);
static int n_exit_fns;

/* ---------------------------------------------------------------- exit */

/* the library's exit, _Exit and abort would halt the console: here they end the compile */
int atexit(void (*fn)(void))
{
    if (n_exit_fns == 32)
        return -1;
    exit_fns[n_exit_fns++] = fn;
    return 0;
}

static void run_exit_fns(void)
{
    while (n_exit_fns)
        exit_fns[--n_exit_fns]();
}

void _Exit(int status)
{
    cc_status = status;
    if (cc_jump_set)
        longjmp(cc_jump, 1);
    for (;;)
        os->frame();            /* not reached: there is always a jump */
}

void exit(int status)
{
    run_exit_fns();
    _Exit(status);
}

void abort(void)
{
    _Exit(134);
}

void v32_main_exit(int status)  /* the start section's call after main: the loader never runs it */
{
    exit(status);
}

/* ---------------------------------------------------------------- the console and the files */

static void out_char(int c)
{
    os->putc(c);
}

static int st_load(const char *name, int **data, int *len)
{
    int h, n, i, c, *d;

    if (!os->exists((char *)name))
        return 0;
    h = os->fopen((char *)name, 0);
    if (h < 0)
        return 0;
    n = os->fsize(h);
    if (n < 0)
        n = 0;
    d = (int *)malloc(n + 1);
    if (!d) {
        os->fclose(h);
        errno = ENOMEM;
        return -1;
    }
    for (i = 0; i < n; i++) {
        c = os->fgetc(h);
        if (c < 0)
            break;
        d[i] = c;
    }
    os->fclose(h);
    *data = d;
    *len = i;
    return 1;
}

static int st_save(const char *name, const int *data, int len)
{
    int h, i, bad = 0;

    h = os->fopen((char *)name, 1);
    if (h < 0) {
        errno = EACCES;
        return -1;
    }
    for (i = 0; i < len && !bad; i++)
        if (os->fputc(h, data[i]) < 0)
            bad = 1;
    if (os->fclose(h) < 0)
        bad = 1;
    if (bad) {
        errno = ENOSPC;
        return -1;
    }
    return 0;
}

static int st_erase(const char *name)
{
    if (os->delete((char *)name) < 0) {
        errno = ENOENT;
        return -1;
    }
    return 0;
}

static int st_rename(const char *from, const char *to)
{
    if (os->rename((char *)from, (char *)to) < 0) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

static int st_size(const char *name)
{
    int h, n;

    if (!os->exists((char *)name))
        return -1;
    h = os->fopen((char *)name, 0);
    if (h < 0)
        return -1;
    n = os->fsize(h);
    os->fclose(h);
    return n;
}

static int st_writable(void)
{
    return 0;
}

static struct v32_store store;

/* ---------------------------------------------------------------- the command line */

static char argtext[DOS_LINE_MAX + 8];
static char *cargv[MAXARGS];
static int cargc;
static char *src[MAXSRC];
static int nsrc;
static char incs[MAXSRC][PATHLEN];
static int nincs;
static char *defs[MAXSRC];
static int ndefs;
static char *outopt;
static char *apiopt;
static int opt_S, opt_d, opt_v, opt_k, opt_c;
static int is_obj[MAXSRC];      /* a .V32O object or .V32A archive among the sources */
static int nobj, ncsrc;

static char srcdir[PATHLEN];        /* the first source's directory, with / (empty: the current one) */
static char srcpath[MAXSRC][PATHLEN];
static char outname[NAMELEN];       /* FILE.COM */
static char asmname[NAMELEN];       /* FILE.ASM or _CCTMP.ASM */
static char tmpcom[NAMELEN];        /* _CCTMP.COM: what ASM writes, renamed FILE.COM when it is there */
static char line[DOS_LINE_MAX + 64];

static void usage(void)
{
    os->puts("usage: CC [-o FILE] [-c] [-S] [-I DIR] [-D NAME[=VAL]] [-d] [-a N] [-v] [-k] FILE.C [FILE.C|FILE.V32O ...]\n"
             "  -c       compile each source to FILE.V32O and stop (link objects by naming them)\n"
             "  -o FILE  output (default FILE.COM, .SYS with -d, next to the first source)\n"
             "  -S       keep the assembly (FILE.ASM)    -k  keep the temporaries\n"
             "  -I DIR   include directory   -D NAME[=VAL]  define a macro\n"
             "  -d       a driver (.SYS)     -a N  API version   -v  stages and figures\n");
}

static void fwd_slashes(char *dst, char *s)
{
    int i;

    for (i = 0; s[i] && i < PATHLEN - 1; i++)
        dst[i] = s[i] == '\\' ? '/' : s[i];
    dst[i] = '\0';
}

static int slashpos(char *s)          /* index just after the last / or the drive's ':' (0: none) */
{
    int i, k = 0;

    for (i = 0; s[i]; i++)
        if (s[i] == '/' || s[i] == ':')
            k = i + 1;
    return k;
}

static int split_args(void)
{
    int p = 0, i, i_;
    char *a;

    cargc = 0;
    i = 0;
    while (os->args[i] && i < DOS_LINE_MAX) {
        argtext[i] = os->args[i];
        i++;
    }
    argtext[i] = '\0';
    for (;;) {
        while (argtext[p] == ' ' || argtext[p] == '\t')
            p++;
        if (!argtext[p])
            break;
        if (cargc == MAXARGS)
            return 0;
        cargv[cargc++] = argtext + p;
        while (argtext[p] && argtext[p] != ' ' && argtext[p] != '\t')
            p++;
        if (argtext[p])
            argtext[p++] = '\0';
    }
    for (i = 0; i < cargc; i++) {
        a = cargv[i];
        if (a[0] != '-' || !a[1]) {
            if (nsrc == MAXSRC)
                return 0;
            src[nsrc] = a;
            i_ = slen(a);
            is_obj[nsrc] = (i_ > 5 && a[i_ - 5] == '.' && (a[i_ - 4] == 'V' || a[i_ - 4] == 'v') && a[i_ - 3] == '3' && a[i_ - 2] == '2' &&
                            (a[i_ - 1] == 'O' || a[i_ - 1] == 'o' || a[i_ - 1] == 'A' || a[i_ - 1] == 'a'));
            if (is_obj[nsrc]) nobj++; else ncsrc++;
            nsrc++;
            continue;
        }
        if (a[2] && (a[1] == 'I' || a[1] == 'i' || a[1] == 'D')) {
            /* -IDIR, -DNAME: the value joined to the option */
            if (a[1] == 'D') {
                if (ndefs == MAXSRC)
                    return 0;
                defs[ndefs++] = a + 2;
            } else {
                if (nincs == MAXSRC)
                    return 0;
                fwd_slashes(incs[nincs++], a + 2);
            }
            continue;
        }
        if (a[2])
            return 0;
        switch (a[1]) {
        case 'S': case 's': opt_S = 1; break;
        case 'c': case 'C': opt_c = 1; break;
        case 'd': opt_d = 1; break;
        case 'v': case 'V': opt_v = 1; break;
        case 'k': case 'K': opt_k = 1; break;
        case 'o': case 'O': case 'I': case 'i': case 'D': case 'a': case 'A':
            if (i + 1 >= cargc)
                return 0;
            i++;
            if (a[1] == 'o' || a[1] == 'O')
                outopt = cargv[i];
            else if (a[1] == 'a' || a[1] == 'A')
                apiopt = cargv[i];
            else if (a[1] == 'D') {
                if (ndefs == MAXSRC)
                    return 0;
                defs[ndefs++] = cargv[i];
            } else {
                if (nincs == MAXSRC)
                    return 0;
                fwd_slashes(incs[nincs++], cargv[i]);
            }
            break;
        default:
            return 0;
        }
    }
    return nsrc > 0 && (ncsrc > 0 || (!opt_c && nobj > 0));
}

/* the names: sources with /, FILE.COM (or -o), FILE.ASM or the temporary */
static void make_names(void)
{
    int i, k, dot;
    char *ext = opt_d ? ".SYS" : ".COM";

    for (i = 0; i < nsrc; i++)
        fwd_slashes(srcpath[i], src[i]);
    for (i = 0; i < nsrc; i++)
        if (is_obj[i]) {                /* v32cc tells objects by ".v32o" / ".v32a" exactly */
            k = slen(srcpath[i]);
            srcpath[i][k - 3] = '3'; srcpath[i][k - 4] = 'v'; srcpath[i][k - 2] = '2';
            if (srcpath[i][k - 1] == 'O') srcpath[i][k - 1] = 'o';
            if (srcpath[i][k - 1] == 'A') srcpath[i][k - 1] = 'a';
        }
    k = slashpos(srcpath[0]);
    for (i = 0; i < k; i++)
        srcdir[i] = srcpath[0][i];
    srcdir[k] = '\0';
    if (k > 1 && srcdir[k - 1] == '/' && srcdir[k - 2] != ':')
        srcdir[k - 1] = '\0';           /* "M:/DIR/" -> "M:/DIR"; "M:/" stays (the root), "M:" too */
    if (outopt) {
        fwd_slashes(outname, outopt);
    } else {
        scopy(outname, srcpath[0]);
        dot = -1;
        for (i = slashpos(outname); outname[i]; i++)
            if (outname[i] == '.')
                dot = i;
        if (dot >= 0)
            outname[dot] = '\0';
        sappend(outname, ext);
    }
    k = slashpos(outname);
    if (opt_S) {
        scopy(asmname, outname);
        dot = -1;
        for (i = k; asmname[i]; i++)
            if (asmname[i] == '.')
                dot = i;
        if (dot >= 0)
            asmname[dot] = '\0';
        sappend(asmname, ".ASM");
    } else {
        for (i = 0; i < k; i++)
            asmname[i] = outname[i];
        asmname[k] = '\0';
        sappend(asmname, "_CCTMP.ASM");
    }
    for (i = 0; i < k; i++)
        tmpcom[i] = outname[i];
    tmpcom[k] = '\0';
    sappend(tmpcom, opt_d ? "_CCTMP.SYS" : "_CCTMP.COM");
}

static void dos_name(char *dst, char *s)      /* back to \ for the command line and the messages */
{
    int i;

    for (i = 0; s[i]; i++)
        dst[i] = s[i] == '/' ? '\\' : s[i];
    dst[i] = '\0';
}

/* ---------------------------------------------------------------- the assembly */

static int find_text(const int *t, int n, char *s, int from)
{
    int i, j;

    for (i = from; i < n; i++) {
        for (j = 0; s[j] && i + j < n && t[i + j] == s[j]; j++)
            ;
        if (!s[j])
            return i;
    }
    return -1;
}

static int put_text(int h, char *s)
{
    while (*s)
        if (os->fputc(h, *s++) < 0)
            return 0;
    return 1;
}

/* write the assembly, patched as v32mod does: the loader calls image word 1 (the global initializer) and word 3
 * (main), and v32cc writes the first call only when there is something to initialize */
static int save_asm(const int *t, int n)
{
    int p, g, h, i, ok = 1, patch;

    p = find_text(t, n, "call __function_main", 0);
    if (p < 0) {
        os->puts("CC: no start section (is main() there?)\n");
        return 0;
    }
    g = find_text(t, n, "call __global_scope_initialization", 0);
    patch = !(g >= 0 && g < p);
    h = os->fopen(asmname, 1);
    if (h < 0) {
        os->print_error();
        return 0;
    }
    for (i = 0; i < n && ok; i++) {
        if (patch && i == p)
            ok = put_text(h, "call __v32mod_noinit\n  ");
        if (ok && os->fputc(h, t[i]) < 0)
            ok = 0;
    }
    if (ok && patch)
        ok = put_text(h, "\n__v32mod_noinit:\n  ret\n");
    if (os->fclose(h) < 0)
        ok = 0;
    if (!ok) {
        os->print_error();
        os->delete(asmname);
    }
    return ok;
}

/* ---------------------------------------------------------------- main */

static void say_frames(char *what, int t0)
{
    int f = os->ticks() - t0;

    os->puts("CC: ");
    os->puts(what);
    os->puts(" ");
    os->putd(f);
    os->puts(" frames (");
    os->putd(f / 60);
    os->putc('.');
    os->putd((f % 60) * 10 / 60);
    os->puts(" s)\n");
}

void main(void)
{
    static char *vargv[MAXARGS + 2 * MAXSRC + 24];
    static char incdir_c[] = "C:/INC";
    int vargc = 0, i, largest = 0, words, *heap, *t, n, t0, r, ok;

    os->set_errorlevel(1);
    if (!split_args()) {
        usage();
        return;
    }
    make_names();

    os->heap_info(0, 0, 0, 0, &largest);
    words = largest - HEAP_SPARE;
    if (words < HEAP_MIN) {
        os->puts("CC: not enough memory (");
        os->putd(largest);
        os->puts(" words free, ");
        os->putd(HEAP_MIN + HEAP_SPARE);
        os->puts(" needed)\n");
        return;
    }
    heap = (int *)os->malloc(words);
    if (!heap) {
        os->puts("CC: not enough memory\n");
        return;
    }
    if (opt_v)
        for (i = 0; i < words; i++)
            heap[i] = HEAP_MARK;
    v32_set_heap(heap, heap + words - 1);
    v32_set_stdout(out_char);
    store.load = st_load;
    store.save = st_save;
    store.erase = st_erase;
    store.rename = st_rename;
    store.size = st_size;
    store.writable = st_writable;
    v32_set_store(&store);

    /* the last source, with the data-size sentinel appended, as a memory file under its own name (a link with objects, or -c,
     * is different: -c has no data layout yet, and with objects the sentinel is a unit of its own, _CCEND.C, linked last) */
    if (!opt_c && !nobj) {
        int *d = 0, len = 0, *s;
        static char tail[] = "\nint __v32mod_end;\n";
        int k = (int)strlen(tail);

        if (st_load(srcpath[nsrc - 1], &d, &len) != 1) {
            os->puts("CC: cannot open ");
            os->puts(src[nsrc - 1]);
            os->putc('\n');
            os->free(heap);
            return;
        }
        s = (int *)malloc(len + k + 1);
        if (!s) {
            os->puts("CC: not enough memory\n");
            os->free(heap);
            return;
        }
        for (i = 0; i < len; i++)
            s[i] = d[i];
        for (i = 0; i < k; i++)
            s[len + i] = tail[i];
        free(d);
        v32_file_add(srcpath[nsrc - 1], s, len + k);
    }
    if (nobj && !opt_c) {
        static char endsrc[] = "int __v32mod_end;\n";
        int k = (int)strlen(endsrc), *e = (int *)malloc(k + 1);

        for (i = 0; i < k; i++)
            e[i] = endsrc[i];
        v32_file_add("_CCEND.C", e, k);
    }
    if (!opt_c)
        v32_file_add(asmname, 0, 0);    /* the output stays in memory until it is patched */

    vargv[vargc++] = "v32cc";
    vargv[vargc++] = "--null";
    vargv[vargc++] = "0";
    if (opt_c) {
        vargv[vargc++] = "-c";          /* objects: no data layout yet (the link has --data-base and --pic-data) */
    } else {
        vargv[vargc++] = "-k";
        vargv[vargc++] = "__v32mod_end";
        vargv[vargc++] = "--data-base";
        vargv[vargc++] = "0";
        vargv[vargc++] = "--pic-data";
    }
    vargv[vargc++] = "--nostdinc";
    if (opt_v)
        vargv[vargc++] = "--stats";
    for (i = 0; i < ndefs; i++) {
        vargv[vargc++] = "-D";
        vargv[vargc++] = defs[i];
    }
    for (i = 0; i < nincs; i++) {
        vargv[vargc++] = "-I";
        vargv[vargc++] = incs[i];
    }
    vargv[vargc++] = "-I";
    vargv[vargc++] = srcdir[0] ? srcdir : ".";
    vargv[vargc++] = "-I";
    vargv[vargc++] = incdir_c;
    if (!opt_c) {
        vargv[vargc++] = "-o";
        vargv[vargc++] = asmname;
    }
    for (i = 0; i < nsrc; i++)
        vargv[vargc++] = srcpath[i];
    if (nobj && !opt_c)
        vargv[vargc++] = "_CCEND.C";
    vargv[vargc] = 0;

    if (opt_v) {
        os->puts("CC: compiling with ");
        os->putd(words);
        os->puts(" words of heap\n");
    }
    t0 = os->ticks();
    cc_status = 0;
    cc_jump_set = 1;
    if (setjmp(cc_jump) == 0) {
        cc_status = v32cc_main(vargc, vargv);
        run_exit_fns();
    }
    cc_jump_set = 0;
    fflush(stdout);
    if (opt_v)
        say_frames("compile:", t0);
    ok = cc_status == 0;
    if (opt_c) {                        /* each source is now FILE.v32o next to it: say so, and stop */
        if (ok)
            for (i = 0; i < nsrc; i++) {
                if (is_obj[i])
                    continue;
                scopy(line, srcpath[i]);
                n = slen(line);
                while (n > 0 && line[n - 1] != '.' && line[n - 1] != '/')
                    n--;
                if (n > 0 && line[n - 1] == '.') {
                    line[n] = '\0';
                    sappend(line, "V32O");
                    dos_name(outname, line);
                    os->puts(outname);
                    os->puts(" written\n");
                }
            }
        os->free(heap);
        if (!ok)
            os->puts("CC: no output written\n");
        os->set_errorlevel(ok ? 0 : 1);
        return;
    }
    t = ok ? (int *)v32_file_data(asmname, &n) : 0;
    if (ok && !t) {
        os->puts("CC: the compiler wrote no assembly\n");
        ok = 0;
    }
    if (ok) {
        t0 = os->ticks();
        ok = save_asm(t, n);
        if (opt_v)
            say_frames("write .ASM:", t0);
    }
    if (opt_v) {
        int top = words;

        while (top > 0 && heap[top - 1] == HEAP_MARK)
            top--;
        os->puts("CC: heap high-water mark ");
        os->putd(top);
        os->puts(" words\n");
    }
    os->free(heap);                     /* the C library is done with: ASM needs the memory */
    if (!ok) {
        os->puts("CC: no output written\n");
        return;
    }

    /* ASM -p -o FILE.COM FILE.ASM */
    scopy(line, "ASM ");
    sappend(line, opt_d ? "-d" : "-p");
    if (apiopt) {
        sappend(line, " -a ");
        sappend(line, apiopt);
    }
    sappend(line, " -o ");
    dos_name(line + slen(line), tmpcom);
    sappend(line, " ");
    dos_name(line + slen(line), asmname);
    if (slen(line) >= DOS_LINE_MAX) {
        os->puts("CC: the ASM command line is too long; the assembly is in ");
        os->puts(asmname);
        os->putc('\n');
        return;
    }
    if (opt_v) {
        os->puts("CC: ");
        os->puts(line);
        os->putc('\n');
    }
    /* ASM writes a temporary, so that a failed assembly leaves an existing FILE.COM as it was. ASM sets errorlevel 1
     * when it fails and writes nothing then; the file is checked as well */
    if (os->exists(tmpcom))
        os->delete(tmpcom);
    t0 = os->ticks();
    r = os->exec(line);
    if (opt_v)
        say_frames("assemble:", t0);
    if (!opt_S && !opt_k)
        os->delete(asmname);
    if (r != 0 && os->exists(tmpcom))
        os->delete(tmpcom);
    if (r != 0 || !os->exists(tmpcom)) {
        os->puts("CC: assembly failed, nothing written\n");
        os->set_errorlevel(1);
        return;
    }
    if (os->exists(outname) && os->delete(outname) < 0) {
        os->print_error();
        os->set_errorlevel(1);
        return;
    }
    if (os->rename(tmpcom, outname) < 0) {
        os->print_error();
        os->set_errorlevel(1);
        return;
    }
    dos_name(line, outname);
    for (r = 0; line[r]; r++)
        if (line[r] >= 'a' && line[r] <= 'z')
            line[r] -= 32;
    os->puts(line);
    os->puts(" written\n");
    r = 0;
    os->set_errorlevel(r ? 1 : 0);
}
