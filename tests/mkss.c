/* ****************************************************************************
 *  mkss.c -- a test helper: make one volume of an image a blank SPACESAVE volume, as FORMAT /S
 *  would (src/fs.c dfs_format; mod/spacesave.c ss_layer_make), with an empty V32DFS volume
 *  inside, word- or byte-addressed. bin/v32mem can then insert files into it. Used by
 *  tests/frag.sh; not installed.
 *
 *    mkss IMAGE N [--byteaddr] [--disk] [RATIO]
 *
 *  IMAGE  a memory card (.memc) or a raw host disk image (--disk: its whole size counts)
 *  N      the volume: 0 a plain image (the whole of it, less the v32dev mailbox on a card),
 *         1..8 the Nth V32DFS entry of the partition table
 *  RATIO  the logical size over the physical one (default 2)
 *
 *  Build:  cc -O2 -o mkss tests/mkss.c
 * ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static uint32_t *ssbase;
struct ss_vol;
static void ss_pread(struct ss_vol *v, int *dst, int off, int n)
{
    (void)v;
    memcpy(dst, ssbase + off, (size_t)n * 4);
}
static void ss_pwrite(struct ss_vol *v, int *src, int off, int n)
{
    (void)v;
    memcpy(ssbase + off, src, (size_t)n * 4);
}
static int *ss_alloc(int words) { return (int *)calloc((size_t)words + 1, 4); }
static void ss_release(int *p) { free(p); }
#include "../mod/ss_core.h"
static void __attribute__((unused)) unused_(void) { (void)ss_lwords; (void)ss_free_estimate; (void)ss_read; }

#define SIG "V32DOS DISK V1"

static void die(const char *m)
{
    fprintf(stderr, "mkss: %s\n", m);
    exit(1);
}

int main(int argc, char **argv)
{
    FILE *f;
    long fsz, nw, i, base = 0, len, hdr = 0;
    unsigned char *b;
    uint32_t *w, sig[24];
    int n, bytes = 0, disk = 0, ratio = 2, k, a;
    struct ss_vol v;
    int blk[SS_B];

    if (argc < 3)
        die("usage: mkss IMAGE N [--byteaddr] [--disk] [RATIO]");
    n = atoi(argv[2]);
    for (a = 3; a < argc; a++) {
        if (strcmp(argv[a], "--byteaddr") == 0)
            bytes = 1;
        else if (strcmp(argv[a], "--disk") == 0)
            disk = 1;
        else
            ratio = atoi(argv[a]);
    }
    f = fopen(argv[1], "rb");
    if (f == NULL)
        die("cannot open the image");
    fseek(f, 0, SEEK_END);
    fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc((size_t)fsz);
    if (b == NULL || fread(b, 1, (size_t)fsz, f) != (size_t)fsz)
        die("cannot read the image");
    fclose(f);
    if (fsz % 4 == 0 && fsz > 8 && memcmp(b, "V32-MEMC", 8) == 0)
        hdr = 8;
    nw = (fsz - hdr) / 4;
    w = malloc((size_t)nw * 4);
    for (i = 0; i < nw; i++)
        w[i] = (uint32_t)b[hdr + i * 4] | ((uint32_t)b[hdr + i * 4 + 1] << 8) |
               ((uint32_t)b[hdr + i * 4 + 2] << 16) | ((uint32_t)b[hdr + i * 4 + 3] << 24);
    len = disk ? nw : nw - 16384;
    if (n > 0) {
        int p, c = 0;

        if (w[21] != 4)
            die("the image is not partitioned");
        for (p = 0; p < 16; p++) {
            uint32_t *e = w + 88 + 8 + p * 8;

            if (e[0] == 1 && ++c == n) {
                base = (long)e[1];
                len = (long)e[2];
                break;
            }
        }
        if (c != n)
            die("no such volume");
    }
    for (k = 0; k < 24; k++)
        sig[k] = 0;
    for (k = 0; SIG[k]; k++)
        sig[k] = (uint8_t)SIG[k];
    sig[20] = 0x56334446u;
    sig[21] = 5;
    memcpy(w + base, sig, sizeof sig);
    ssbase = w + base;
    memset(&v, 0, sizeof v);
    if (!ss_make(&v, (int)len, ratio) || !ss_open(&v, (int)len))
        die("ss_make failed");
    memset(blk, 0, sizeof blk);
    for (k = 0; SIG[k]; k++)
        blk[k] = (uint8_t)SIG[k];
    blk[20] = 0x56334446;
    blk[21] = bytes ? 2 : 1;
    if (!ss_write(&v, blk, 0, SS_B) || !ss_sync(&v))
        die("cannot write the inner volume");
    ss_close(&v);
    for (i = 0; i < nw; i++) {
        b[hdr + i * 4] = (unsigned char)w[i];
        b[hdr + i * 4 + 1] = (unsigned char)(w[i] >> 8);
        b[hdr + i * 4 + 2] = (unsigned char)(w[i] >> 16);
        b[hdr + i * 4 + 3] = (unsigned char)(w[i] >> 24);
    }
    f = fopen(argv[1], "wb");
    if (f == NULL || fwrite(b, 1, (size_t)fsz, f) != (size_t)fsz || fclose(f) != 0)
        die("cannot write the image");
    printf("volume %d: compressed, %d logical words, %s inside\n", n, v.nblk * SS_B, bytes ? "byte-addressed" : "word-addressed");
    return 0;
}
