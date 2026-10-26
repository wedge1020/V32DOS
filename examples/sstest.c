/* sstest.c -- a PC test for mod/ss_core.h, the compressed volume of
 * SPACESAVE.SYS: random reads and writes of text-like, binary and zero data
 * against a plain array that must always agree, a reopen of the volume, and
 * the card filling up.   cc -O1 -o sstest examples/sstest.c && ./sstest */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int *card;                 /* the volume's words, 0 = its first word */
static int pwrites, preads;

struct ss_vol;
static void ss_pread(struct ss_vol *v, int *dst, int off, int n);
static void ss_pwrite(struct ss_vol *v, int *src, int off, int n);
static int *ss_alloc(int words) { return calloc(words, sizeof(int)); }
static void ss_release(int *p) { free(p); }

#include "../mod/ss_core.h"

static int span;
static void ss_pread(struct ss_vol *v, int *dst, int off, int n)
{
    if (off < 0 || off + n > span) { printf("BAD pread %d+%d\n", off, n); exit(1); }
    memcpy(dst, card + off, n * sizeof(int)); preads++;
}
static void ss_pwrite(struct ss_vol *v, int *src, int off, int n)
{
    if (off < 0 || off + n > span) { printf("BAD pwrite %d+%d\n", off, n); exit(1); }
    memcpy(card + off, src, n * sizeof(int)); pwrites++;
}

static unsigned rs = 12345;
static int rnd(int n) { rs = rs * 1103515245u + 12345u; return (int)((rs >> 8) % (unsigned)n); }

static const char *text = "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG. V32DOS KEEPS FILES ON A MEMORY CARD, ";

static void fill(int *p, int n, int kind)
{
    int i;
    for (i = 0; i < n; i++) {
        if (kind == 0) p[i] = 0;
        else if (kind == 1) p[i] = text[(i + rnd(3)) % strlen(text)];
        else if (kind == 2) p[i] = (int)(rnd(65536) * 65537u * (rnd(2) ? 1 : 0)) ;
        else if (kind == 3) p[i] = rnd(256);
        else p[i] = (i % 7 == 0) ? 0x12340000 + i : 0;
    }
}

int main(void)
{
    struct ss_vol v;
    int *ref, *tmp, *chk;
    int L, i, it, off, n, kind, bad = 0, fails = 0, written = 0;
    int ratio, sp;

    for (ratio = 2; ratio <= 4; ratio += 2) {
        sp = ratio == 2 ? 20000 : 65536;
        span = sp;
        card = calloc(span, sizeof(int));
        memset(&v, 0, sizeof v);
        if (!ss_make(&v, span, ratio)) { printf("make failed\n"); return 1; }
        if (!ss_open(&v, span)) { printf("open failed\n"); return 1; }
        L = ss_lwords(&v);
        printf("ratio %d: %d words -> %d logical words (%d blocks, %d clusters)\n",
               ratio, span, L, v.nblk, v.ncl);
        ref = calloc(L, sizeof(int));
        tmp = calloc(2000, sizeof(int));
        chk = calloc(2000, sizeof(int));
        for (it = 0; it < 6000; it++) {
            n = 1 + rnd(900);
            off = rnd(L - n);
            kind = rnd(5);
            if (rnd(4) == 0) {                  /* a block-aligned write */
                off = rnd(L / SS_B - 4) * SS_B;
                n = SS_B * (1 + rnd(3));
            }
            fill(tmp, n, kind);
            if (ss_write(&v, tmp, off, n) & ss_sync(&v)) {
                memcpy(ref + off, tmp, n * sizeof(int));
                written++;
            } else {
                fails++;
                v.failed = 0;
                /* a failed write may have stored part of it: only blocks wholly outside matter;
                 * resync the reference from the volume */
                ss_read(&v, ref + off - off % SS_B, off - off % SS_B, 1); /* touch */
                for (i = off / SS_B; i <= (off + n - 1) / SS_B; i++)
                    ss_read(&v, ref + i * SS_B, i * SS_B, SS_B);
            }
            if (it % 50 == 0) {
                off = rnd(L - 1000);
                ss_read(&v, chk, off, 1000);
                if (memcmp(chk, ref + off, 1000 * sizeof(int))) { printf("MISMATCH at it %d\n", it); bad++; }
            }
        }
        /* all of it, then reopened */
        for (off = 0; off < L; off += 1000) {
            n = L - off < 1000 ? L - off : 1000;
            ss_read(&v, chk, off, n);
            if (memcmp(chk, ref + off, n * sizeof(int))) { printf("MISMATCH full read at %d\n", off); bad++; break; }
        }
        ss_close(&v);
        memset(&v, 0, sizeof v);
        if (!ss_open(&v, span)) { printf("reopen failed\n"); return 1; }
        for (off = 0; off < L; off += 1000) {
            n = L - off < 1000 ? L - off : 1000;
            ss_read(&v, chk, off, n);
            if (memcmp(chk, ref + off, n * sizeof(int))) { printf("MISMATCH after reopen at %d\n", off); bad++; break; }
        }
        printf("  %d writes ok, %d refused (full), %d clusters used of %d, %d blocks stored, bad=%d\n",
               written, fails, v.used_cl, v.ncl, v.nz, bad);
        free(card); free(ref); free(tmp); free(chk);
    }

    /* compression ratios */
    {
        int kinds[4] = {1, 3, 2, 4}, k;
        const char *names[4] = {"text, one char a word", "random bytes, one a word", "random 32-bit words", "sparse words"};
        for (k = 0; k < 4; k++) {
            span = 40000;
            card = calloc(span, sizeof(int));
            memset(&v, 0, sizeof v);
            ss_make(&v, span, 4);
            ss_open(&v, span);
            tmp = calloc(SS_B, sizeof(int));
            for (i = 0; i < 40; i++) { fill(tmp, SS_B, kinds[k]); ss_write(&v, tmp, i * SS_B, SS_B); }
            printf("  %-28s %5d words stored in %4d words (%.2f:1)\n", names[k], 40 * SS_B, v.used_cl * SS_C,
                   (double)(40 * SS_B) / (v.used_cl * SS_C));
            free(card); free(tmp);
        }
    }
    printf(bad ? "FAILED\n" : "all ok\n");
    return bad != 0;
}
