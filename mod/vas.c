/* ****************************************************************************
 *  vas.c -- V32AS.COM, the host assembler v32as on the console: v32as's own sources
 *  (toolchain/src/v32as/src/*.c except ld.c, and the flex/bison output in gen/, UNMODIFIED)
 *  with v32cc's hosted C library, and this file as the glue, built as one V32DOS PROGRAM
 *  module by mod/buildvas.sh (the recipe of CC.COM, mod/cc.c).
 *
 *    V32AS [options] file.asm [more.asm ...]        every option of the host tool:
 *        -b -c -g -w -D/-U -I -o FILE -r FILE -C --map FILE --symbols FILE --symbols-all -E -P -s -v --stats ...
 *
 *  Its output is a VBIN (or an object with -c, a listing with -T/-n, the relocation list with -r), the same
 *  bytes as the host tool's. It is NOT a module assembler: ASM.COM (mod/asm.c, the hand-written assembler that
 *  knows the module convention) stays what builds .COM and .SYS files, and what CC uses. See docs/ASM-NOTES.md.
 *
 *  Paths may be written with \ or /; the command line is split on blanks (no quoting). The interactive mode of
 *  v32as (no file named) is not available: V32AS prints its usage. Exit status: errorlevel 0 / 1.
 *  The heap is one block taken from os->malloc (all the free memory but HEAP_SPARE), as in CC.COM.
 * ****************************************************************************/

#undef main                     /* the build names v32as's main v32as_main (-Dmain=v32as_main) */
#include "dosmod.h"             /* `os`: the first global, data word 0 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <errno.h>

int v32as_main(int argc, char **argv);

#define MAXARGS     64
#define PATHLEN     (DOS_MAX_PATH + 8)
#define HEAP_MIN    131072      /* the least heap worth trying with */
#define HEAP_SPARE  65536       /* left to V32DOS while assembling */

static jmp_buf cc_jump;
static int cc_jump_set;
static int cc_status;
static void (*exit_fns[32])(void);
static int n_exit_fns;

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
/* ---------------------------------------------------------------- the command line and main */

static char argtext[DOS_LINE_MAX + 8];
static char *vargv[MAXARGS + 2];

void main(void)
{
    int vargc = 0, i, largest = 0, words, *heap, p = 0;
    char *a;

    os->set_errorlevel(1);
    for (i = 0; os->args[i] && i < DOS_LINE_MAX; i++)
        argtext[i] = os->args[i] == '\\' ? '/' : os->args[i];
    argtext[i] = '\0';
    vargv[vargc++] = "v32as";
    for (;;) {
        while (argtext[p] == ' ' || argtext[p] == '\t')
            p++;
        if (!argtext[p])
            break;
        if (vargc == MAXARGS) {
            os->puts("V32AS: too many arguments\n");
            return;
        }
        a = argtext + p;
        vargv[vargc++] = a;
        while (argtext[p] && argtext[p] != ' ' && argtext[p] != '\t')
            p++;
        if (argtext[p])
            argtext[p++] = '\0';
    }
    vargv[vargc] = 0;
    if (vargc == 1) {
        os->puts("usage: V32AS [options] file.asm [more.asm ...]   (the host v32as: -b -c -g -o FILE -r FILE --map FILE --symbols FILE -E ...)\n");
        return;
    }
    os->heap_info(0, 0, 0, 0, &largest);
    words = largest - HEAP_SPARE;
    if (words < HEAP_MIN) {
        os->puts("V32AS: not enough memory\n");
        return;
    }
    heap = (int *)os->malloc(words);
    if (!heap) {
        os->puts("V32AS: not enough memory\n");
        return;
    }
    v32_set_heap(heap, heap + words - 1);
    v32_set_stdout(out_char);
    store.load = st_load;
    store.save = st_save;
    store.erase = st_erase;
    store.rename = st_rename;
    store.size = st_size;
    store.writable = st_writable;
    v32_set_store(&store);

    cc_status = 0;
    cc_jump_set = 1;
    if (setjmp(cc_jump) == 0) {
        cc_status = v32as_main(vargc, vargv);
        run_exit_fns();
    }
    cc_jump_set = 0;
    fflush(stdout);
    os->free(heap);
    os->set_errorlevel(cc_status ? 1 : 0);
}
