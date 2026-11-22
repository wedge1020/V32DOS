/* ****************************************************************************
 *  v32frag.c -- scatter the files of a V32DOS volume image, for showing DEFRAG.
 *
 *  A V32DFS file is one run of units (words, or bytes on a byte-addressed
 *  volume) placed first fit; what "fragments" is the free space between the
 *  files (mod/dfsscan.h). v32frag moves the files of a volume apart: it puts
 *  them in a new order and spreads part of the free space between them as
 *  gaps, so that DEFRAG has work to do. Nothing but the files' places
 *  changes: every path, size and byte of every file, every directory entry,
 *  the boot sector, the BIOS settings, the other partitions and the v32dev
 *  mailbox stay as they were. The free space is cleared to zeros.
 *
 *  It works on
 *    - memory card images (.memc: "V32-MEMC" + 262144 words, or the raw
 *      1048576 bytes) and v32dev host disk images (raw words, 4 bytes each,
 *      little endian, any size);
 *    - plain (one volume) and partitioned (layout v4, docs/BOOT.md) images;
 *    - word-addressed (V32DFS 1), byte-addressed (2, BYTEADDR.SYS) and
 *      compressed (5, SPACESAVE.SYS, holding a 1 or a 2) volumes.
 *
 *  Safety: the image is read whole, the new layout is built in memory, then
 *  written to IMAGE.tmp, which is read back from the file and checked
 *  against the original (every file by content, everything else word for
 *  word) before it replaces IMAGE. The original is kept as IMAGE.bak (unless
 *  one is there already, or -o / --no-backup). A volume with damaged entries
 *  (files outside it, or on the same units) is left alone: run CHKDSK /F.
 *  Close the image in the emulator first (it does not notice outside
 *  changes and would write its own copy back).
 *
 *  Before it keeps a layout, v32frag runs DEFRAG's own algorithm
 *  (mod/defrag.c, step()) on the directory and makes sure DEFRAG can finish
 *  it; a layout it would get stuck on is thrown away and another seed tried.
 *  The report says what DEFRAG should do: moves, "step aside" moves, units.
 *
 *  Build:   cc -O2 -o v32frag v32frag.c        (make tools: bin/v32frag)
 *
 *  Usage:
 *    v32frag [options] IMAGE            scatter the files of IMAGE's volume(s)
 *    v32frag -n [options] IMAGE         only look: the figures DEFRAG /A gives,
 *                                       and what DEFRAG would do now
 *    v32frag --compare A B              do A and B hold the same files? (every
 *                                       volume; paths, sizes and contents,
 *                                       not places). Exit 0 same, 1 not
 *
 *    -p N          volume N (1-8) of a partitioned image (default 1);
 *                  -p all: every volume
 *    -o OUT        write the result to OUT; IMAGE is not touched
 *    --no-backup   no IMAGE.bak
 *    --seed N      the layout's seed (default 1): the same seed, the same layout
 *    --scatter P   per cent of the free space put between files (1-99, default 75);
 *                  the rest stays above the last file
 *    --gaps N      how many gaps between files (default: one before each file)
 *    --order O     shuffle (default), reverse (the last file first) or keep
 *    --allow-stuck keep a layout even if DEFRAG could not finish it
 *    --card | --disk   what IMAGE is when its size does not say (a raw
 *                  1048576-byte file is taken as a card; --disk: a 1 MiB host disk)
 *    -m            draw a small map of each volume, before and after
 *    -v            list every file: old place -> new place
 *
 *  Exit status: 0 done (or nothing to do), 1 an error, nothing written.
 * ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ---- the on-media format, mirroring src/fs.c, mod/dosapi.h, tools/v32mem.c ---- */

#define CARD_WORDS   262144L
#define CARD_V32DEV  16384L
#define CARD_USABLE  (CARD_WORDS - CARD_V32DEV)
#define SIG_WORDS    20
#define CARD_SIG     "V32DOS DISK V1"
#define DFS_MAGIC    0x56334446u
#define DFS_VERSION  1
#define DFS_VERSION_BYTE 2
#define DFS_VERSION_PART 4
#define DFS_VERSION_SPACE 5
#define SET_START    24
#define SET_WORDS    64
#define BOOT_START   (SET_START + SET_WORDS)
#define BOOT_AREA    4096
#define BOOT_HEADER  136
#define BOOT_MAGIC   0x42323356u
#define BOOT_PARTS   16
#define BOOT_PART_AT 8
#define BOOT_PART_WORDS 8
#define PART_DFS     1
#define PART_V32DEV  2
#define PART_BOOT    3
#define PART_NIX     4
#define DOS_VOLUMES  8
#define DIR_START    24
#define NENTRIES     192
#define PATH_CHARS   63
#define ENTRY_WORDS  (PATH_CHARS + 2)
#define DATA_START   (DIR_START + (long)NENTRIES * ENTRY_WORDS)     /* 12504 words */
#define BENTRY_WORDS 18
#define BDATA_START  (DIR_START + (long)NENTRIES * BENTRY_WORDS)    /* 3480 words */
#define IMG_MAGIC    "V32-MEMC"
#define IMG_HDR      8L

/* ---- SPACESAVE: the driver's own code, on a word array ---- */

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
static void __attribute__((unused)) ss_helpers_unused(void) { (void)ss_lwords; (void)ss_free_estimate; }

/* ---- small things ---- */

static void die(const char *msg, const char *arg)
{
    fprintf(stderr, "v32frag: ");
    fprintf(stderr, msg, arg);
    fprintf(stderr, "\n");
    exit(1);
}

static void *xmalloc(size_t n)
{
    void *p = calloc(n ? n : 1, 1);

    if (p == NULL)
        die("out of memory%s", "");
    return p;
}

static uint32_t crc_table[256];

static void crc_init(void)
{
    uint32_t c, n, k;

    for (n = 0; n < 256; n++) {
        c = n;
        for (k = 0; k < 8; k++)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[n] = c;
    }
}

static uint32_t crc_byte(uint32_t c, unsigned b)
{
    return crc_table[(c ^ b) & 0xFF] ^ (c >> 8);
}

static uint32_t rng_state = 1;

static uint32_t rnd(void)
{
    uint32_t x = rng_state;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return x;
}

static void seed_rng(unsigned long s)
{
    int i;

    rng_state = (uint32_t)(s * 2654435761u) ^ 0x9E3779B9u;
    if (rng_state == 0)
        rng_state = 1;
    for (i = 0; i < 8; i++)
        rnd();
}

static void comma(long n, char *out)
{
    char t[32];
    int len, i, j = 0;

    sprintf(t, "%ld", n);
    len = (int)strlen(t);
    for (i = 0; i < len; i++) {
        if (i > 0 && (len - i) % 3 == 0 && t[i - 1] != '-')
            out[j++] = ',';
        out[j++] = t[i];
    }
    out[j] = '\0';
}

/* ---- an image file ---- */

struct image {
    const char *path;
    uint32_t *w;                /* all its words */
    long nw;
    unsigned char hdr[IMG_HDR]; /* the V32-MEMC header, when it has one */
    int had_hdr;
    int card;                   /* 1 a memory card, 0 a host disk */
};

static int force_kind;          /* 0 by size, 1 --card, 2 --disk */

static int load_image(struct image *im, const char *path, int quiet)
{
    FILE *f;
    long fsz, i;
    unsigned char *b;

    memset(im, 0, sizeof *im);
    im->path = path;
    f = fopen(path, "rb");
    if (f == NULL) {
        if (!quiet)
            fprintf(stderr, "v32frag: cannot open '%s'\n", path);
        return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (fsz = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        if (!quiet)
            fprintf(stderr, "v32frag: cannot read '%s'\n", path);
        return 0;
    }
    if (fsz == IMG_HDR + CARD_WORDS * 4) {
        if (fread(im->hdr, 1, IMG_HDR, f) != (size_t)IMG_HDR || memcmp(im->hdr, IMG_MAGIC, IMG_HDR) != 0) {
            fclose(f);
            if (!quiet)
                fprintf(stderr, "v32frag: '%s' has a corrupt V32-MEMC header\n", path);
            return 0;
        }
        im->had_hdr = 1;
        im->card = 1;
        fsz -= IMG_HDR;
        if (force_kind == 2) {
            fclose(f);
            if (!quiet)
                fprintf(stderr, "v32frag: '%s' is a memory card (it has the V32-MEMC header), not a host disk\n", path);
            return 0;
        }
    } else if (fsz == CARD_WORDS * 4 && force_kind != 2) {
        im->card = 1;
    } else if (force_kind == 1) {
        fclose(f);
        if (!quiet)
            fprintf(stderr, "v32frag: '%s' is not the size of a memory card (1048576 or 1048584 bytes)\n", path);
        return 0;
    } else if (fsz % 4 != 0 || fsz < (DATA_START + 64) * 4) {
        fclose(f);
        if (!quiet)
            fprintf(stderr, "v32frag: '%s' is neither a memory card nor a host disk image "
                    "(a disk is whole words, at least %ld bytes)\n", path, (long)(DATA_START + 64) * 4);
        return 0;
    }
    im->nw = fsz / 4;
    b = (unsigned char *)xmalloc((size_t)fsz);
    if (fread(b, 1, (size_t)fsz, f) != (size_t)fsz) {
        free(b);
        fclose(f);
        if (!quiet)
            fprintf(stderr, "v32frag: '%s' is truncated\n", path);
        return 0;
    }
    fclose(f);
    im->w = (uint32_t *)xmalloc((size_t)im->nw * 4);
    for (i = 0; i < im->nw; i++)
        im->w[i] = (uint32_t)b[i * 4] | ((uint32_t)b[i * 4 + 1] << 8) |
                   ((uint32_t)b[i * 4 + 2] << 16) | ((uint32_t)b[i * 4 + 3] << 24);
    free(b);
    return 1;
}

static int write_image(const struct image *im, const char *path)
{
    FILE *f;
    unsigned char *b;
    long i;
    int bad = 0;

    f = fopen(path, "wb");
    if (f == NULL)
        return 0;
    b = (unsigned char *)xmalloc((size_t)im->nw * 4);
    for (i = 0; i < im->nw; i++) {
        b[i * 4] = (unsigned char)(im->w[i] & 0xFF);
        b[i * 4 + 1] = (unsigned char)((im->w[i] >> 8) & 0xFF);
        b[i * 4 + 2] = (unsigned char)((im->w[i] >> 16) & 0xFF);
        b[i * 4 + 3] = (unsigned char)((im->w[i] >> 24) & 0xFF);
    }
    if (im->had_hdr && fwrite(im->hdr, 1, IMG_HDR, f) != (size_t)IMG_HDR)
        bad = 1;
    if (!bad && fwrite(b, 1, (size_t)im->nw * 4, f) != (size_t)im->nw * 4)
        bad = 1;
    free(b);
    if (fflush(f) != 0)
        bad = 1;
    if (fclose(f) != 0)
        bad = 1;
    return !bad;
}

static int copy_file(const char *from, const char *to)
{
    FILE *a, *b;
    char buf[65536];
    size_t n;
    int bad = 0;

    a = fopen(from, "rb");
    if (a == NULL)
        return 0;
    b = fopen(to, "wb");
    if (b == NULL) {
        fclose(a);
        return 0;
    }
    while ((n = fread(buf, 1, sizeof buf, a)) > 0)
        if (fwrite(buf, 1, n, b) != n) {
            bad = 1;
            break;
        }
    if (ferror(a))
        bad = 1;
    fclose(a);
    if (fclose(b) != 0)
        bad = 1;
    return !bad;
}

static int file_exists(const char *p)
{
    FILE *f = fopen(p, "rb");

    if (f == NULL)
        return 0;
    fclose(f);
    return 1;
}

/* ---- the volumes of an image ---- */

struct vol {
    int num;                    /* 1.. as V32DOS names them: MEM:, MEM2: ... */
    long base, len;             /* where on the image, in words */
    int part;                   /* the table entry, -1 for a plain image */
};

static int sig_ours(const uint32_t *w)
{
    int i, ended = 0;

    for (i = 0; i < SIG_WORDS; i++) {
        uint32_t exp = 0;

        if (!ended) {
            exp = (uint8_t)CARD_SIG[i];
            if (CARD_SIG[i] == '\0')
                ended = 1;
        }
        if (w[i] != exp)
            return 0;
    }
    return 1;
}

static int pr_ok(const uint32_t *e, long bootsz, long limit)
{
    return (long)e[1] >= BOOT_START + bootsz && e[2] > 0 && (long)e[1] + (long)e[2] <= limit;
}

static int p_overlap(const uint32_t *a, const uint32_t *b)
{
    return (long)a[1] < (long)b[1] + (long)b[2] && (long)b[1] < (long)a[1] + (long)a[2];
}

/* mod/partok.h's part_mountable */
static int mountable(const uint32_t *bs, long bootsz, int p, long limit)
{
    const uint32_t *e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS, *o;
    int q;

    if (e[0] != PART_DFS || !pr_ok(e, bootsz, limit))
        return 0;
    for (q = 0; q < BOOT_PARTS; q++) {
        o = bs + BOOT_PART_AT + q * BOOT_PART_WORDS;
        if ((o[0] == PART_V32DEV || o[0] == PART_BOOT || o[0] == PART_NIX) && o[2] > 0 && p_overlap(e, o))
            return 0;
        if (q < p && o[0] == PART_DFS && pr_ok(o, bootsz, limit) && p_overlap(e, o))
            return 0;
    }
    return 1;
}

/* The volumes V32DOS mounts from the image, as src/fs.c finds them (dfs_mount_card, dsk_mount_all).
 * The count; -1 for a partitioned image whose table is damaged. */
static int find_volumes(const struct image *im, struct vol *v, int *parted)
{
    const uint32_t *w = im->w;
    long limit = im->card ? CARD_USABLE : im->nw;
    int n = 0, p;

    *parted = 0;
    if (sig_ours(w) && w[20] == DFS_MAGIC && w[21] == DFS_VERSION_PART) {
        *parted = 1;
        if (w[22] != BOOT_START || w[23] < BOOT_HEADER || w[23] > BOOT_AREA || w[BOOT_START] != BOOT_MAGIC)
            return -1;
        for (p = 0; p < BOOT_PARTS && n < DOS_VOLUMES; p++) {
            const uint32_t *e = w + BOOT_START + BOOT_PART_AT + p * BOOT_PART_WORDS;

            if (!mountable(w + BOOT_START, (long)w[23], p, limit))
                continue;
            v[n].num = n + 1;
            v[n].base = (long)e[1];
            v[n].len = (long)e[2];
            v[n].part = p;
            n++;
        }
        if (n > 0 || im->card)
            return n;
        *parted = 0;                    /* a host disk with nothing of ours in its table: the whole disk */
    }
    v[0].num = 1;
    v[0].base = 0;
    v[0].len = limit;
    v[0].part = -1;
    return 1;
}

static void vol_name(const struct image *im, int num, char *out)
{
    const char *d = im->card ? "MEM" : "DISK";

    if (num <= 1)
        sprintf(out, "%s:", d);
    else
        sprintf(out, "%s%d:", d, num);
}

/* ---- a volume opened: its V32DFS words (the logical ones, for a compressed volume) ---- */

struct ent {
    char path[PATH_CHARS + 1];
    long start, size;           /* size -1: a directory */
    uint32_t crc;               /* of the file's units */
};

struct ovol {
    struct vol v;
    uint32_t *win;              /* the V32DFS volume's words */
    long words;
    int ss;                     /* it is the volume inside a compressed one */
    int bmode;                  /* byte-addressed */
    long D, T;                  /* first data unit, units in all */
    struct ent e[NENTRIES];
    char why[120];              /* why it cannot be used, "" when it can */
};

static uint32_t get_unit(const struct ovol *o, long u)
{
    return o->bmode ? (o->win[u >> 2] >> ((u & 3) * 8)) & 0xFF : o->win[u];
}

static void put_unit(struct ovol *o, long u, uint32_t x)
{
    if (!o->bmode) {
        o->win[u] = x;
        return;
    }
    o->win[u >> 2] = (o->win[u >> 2] & ~(0xFFu << ((u & 3) * 8))) | ((x & 0xFF) << ((u & 3) * 8));
}

static long ent_base(const struct ovol *o, int i)
{
    return DIR_START + (long)i * (o->bmode ? BENTRY_WORDS : ENTRY_WORDS);
}

static long ent_tail(const struct ovol *o, int i)
{
    return ent_base(o, i) + (o->bmode ? 16 : PATH_CHARS);
}

static int holds_data(const struct ovol *o, int i)
{
    const struct ent *e = &o->e[i];

    return e->path[0] != '\0' && e->size > 0 && e->start >= o->D && e->start <= o->T - e->size;
}

static void read_dir(struct ovol *o)
{
    int i, k;
    long w, u;
    uint32_t c;

    for (i = 0; i < NENTRIES; i++) {
        struct ent *e = &o->e[i];

        w = ent_base(o, i);
        for (k = 0; k < PATH_CHARS; k++) {
            c = o->bmode ? (o->win[w + (k >> 2)] >> ((k & 3) * 8)) & 0xFF : o->win[w + k] & 0xFF;
            if (c == 0)
                break;
            e->path[k] = (char)c;
        }
        e->path[k] = '\0';
        e->start = (long)(int32_t)o->win[ent_tail(o, i)];
        e->size = (long)(int32_t)o->win[ent_tail(o, i) + 1];
        e->crc = 0;
        if (holds_data(o, i)) {
            uint32_t crc = 0xFFFFFFFFu;

            for (u = e->start; u < e->start + e->size; u++) {
                c = get_unit(o, u);
                crc = crc_byte(crc, c);
                if (!o->bmode) {
                    crc = crc_byte(crc, c >> 8);
                    crc = crc_byte(crc, c >> 16);
                    crc = crc_byte(crc, c >> 24);
                }
            }
            e->crc = ~crc;
        }
    }
}

/* the SPACESAVE ratio a compressed volume was made with (tools/v32mem.c ss_pack_window) */
static int ss_ratio_of(long phys, long nblk)
{
    return (int)((nblk * SS_B + (phys - SS_HDR - nblk) / 2) / (phys - SS_HDR - nblk));
}

static int open_volume(const struct image *im, const struct vol *v, struct ovol *o)
{
    const uint32_t *p = im->w + v->base;
    uint32_t ver;

    memset(o, 0, sizeof *o);
    o->v = *v;
    if (v->len < DATA_START + 16) {
        sprintf(o->why, "too small for a V32DFS volume");
        return 0;
    }
    if (!sig_ours(p) || p[20] != DFS_MAGIC) {
        sprintf(o->why, "not a V32DOS volume (blank, unformatted or another system's)");
        return 0;
    }
    ver = p[21];
    if (ver == DFS_VERSION_SPACE) {
        struct ss_vol sv;
        long b;

        memset(&sv, 0, sizeof sv);
        ssbase = (uint32_t *)p;
        if (!ss_open(&sv, (int)v->len)) {
            sprintf(o->why, "a compressed volume that is damaged");
            return 0;
        }
        o->words = (long)sv.nblk * SS_B;
        o->win = (uint32_t *)xmalloc((size_t)o->words * 4);
        for (b = 0; b < sv.nblk; b++)
            ss_read(&sv, (int *)&o->win[b * SS_B], (int)(b * SS_B), SS_B);
        ss_close(&sv);
        o->ss = 1;
        if (!sig_ours(o->win) || o->win[20] != DFS_MAGIC ||
            (o->win[21] != DFS_VERSION && o->win[21] != DFS_VERSION_BYTE)) {
            sprintf(o->why, "a compressed volume with no V32DFS volume in it (not formatted inside)");
            return 0;
        }
        ver = o->win[21];
    } else if (ver == DFS_VERSION || ver == DFS_VERSION_BYTE) {
        o->words = v->len;
        o->win = (uint32_t *)xmalloc((size_t)o->words * 4);
        memcpy(o->win, p, (size_t)o->words * 4);
    } else {
        sprintf(o->why, "a V32DFS volume of format %lu, which v32frag does not know", (unsigned long)ver);
        return 0;
    }
    o->bmode = ver == DFS_VERSION_BYTE;
    o->D = o->bmode ? BDATA_START * 4 : DATA_START;
    o->T = o->bmode ? o->words * 4 : o->words;
    if (o->T <= o->D) {
        sprintf(o->why, "too small for a V32DFS volume");
        return 0;
    }
    read_dir(o);
    return 1;
}

static void close_volume(struct ovol *o)
{
    free(o->win);
    o->win = NULL;
}

/* ---- the map of the space, as mod/dfsscan.h ---- */

struct scan {
    int n;                      /* files that hold data */
    int idx[NENTRIES];          /* their entries, by start */
    long holes, free, largest;
};

static void scan_files(const long *st, const long *sz, int n, int *idx)
{
    int i, j;

    for (i = 0; i < n; i++) {
        j = i;
        while (j > 0 && st[idx[j - 1]] > st[i]) {
            idx[j] = idx[j - 1];
            j--;
        }
        idx[j] = i;
    }
    (void)sz;
}

/* the gaps (after scan_files); at[]/len[] may be NULL */
static long scan_holes(const long *st, const long *sz, int n, const int *idx, long D, long T,
                       long *at, long *len, long *freeu, long *largest)
{
    long pos = D, s, e, h = 0;
    int i;

    *freeu = 0;
    *largest = 0;
    for (i = 0; i < n; i++) {
        s = st[idx[i]];
        e = s + sz[idx[i]];
        if (s > pos) {
            if (at) {
                at[h] = pos;
                len[h] = s - pos;
            }
            *freeu += s - pos;
            if (s - pos > *largest)
                *largest = s - pos;
            h++;
        }
        if (e > pos)
            pos = e;
    }
    if (T > pos) {
        if (at) {
            at[h] = pos;
            len[h] = T - pos;
        }
        *freeu += T - pos;
        if (T - pos > *largest)
            *largest = T - pos;
        h++;
    }
    return h;
}

static int scattered(long freeu, long largest)
{
    if (freeu <= 0)
        return 0;
    return (int)(100 - (largest * 100) / freeu);
}

/* ---- DEFRAG, on paper: mod/defrag.c's compact() and step() ---- */

struct sim {
    int result;                 /* 1 finished, -2 stuck */
    int moves, asides;
    long units;
};

static void simulate(const long *st0, const long *sz, int n, long D, long T, struct sim *r)
{
    long st[NENTRIES], at[NENTRIES + 2], len[NENTRIES + 2], fr, lg;
    int idx[NENTRIES], guard = 3 * n + 24, h, k, a, i, best, f, j;
    long nh;

    memcpy(st, st0, sizeof(long) * (size_t)n);
    r->moves = r->asides = 0;
    r->units = 0;
    for (;;) {
        scan_files(st, sz, n, idx);
        nh = scan_holes(st, sz, n, idx, D, T, at, len, &fr, &lg);
        h = -1;
        for (k = 0; k < nh; k++)
            if (at[k] + len[k] < T) {
                h = k;
                break;
            }
        if (h < 0) {
            r->result = 1;
            return;
        }
        a = -1;
        for (i = 0; i < n; i++)
            if (st[idx[i]] == at[h] + len[h]) {
                a = idx[i];
                break;
            }
        if (a < 0) {
            r->result = 1;
            return;
        }
        if (sz[a] <= len[h]) {
            st[a] = at[h];
        } else {
            best = -1;
            for (i = 0; i < n; i++) {
                int e = idx[i];

                if (st[e] > at[h] && sz[e] <= len[h] && (best < 0 || sz[e] > sz[best]))
                    best = e;
            }
            if (best >= 0) {
                a = best;
                st[a] = at[h];
            } else {
                f = -1;
                for (j = 0; j < nh; j++)
                    if (j != h && len[j] >= sz[a]) {
                        f = j;
                        break;
                    }
                if (f < 0) {
                    r->result = -2;
                    return;
                }
                r->asides++;
                st[a] = at[f];
            }
        }
        r->moves++;
        r->units += sz[a];
        if (--guard <= 0) {
            r->result = -2;
            return;
        }
    }
}

/* ---- options ---- */

static int opt_all, opt_part = 1, opt_analyse, opt_map, opt_verbose, opt_allow_stuck, opt_nobackup;
static int opt_scatter = 75, opt_gaps = -1, opt_order;      /* order: 0 shuffle, 1 reverse, 2 keep */
static unsigned long opt_seed = 1;
static int cur_scatter;                 /* the scatter being tried */
static const char *opt_out;

/* ---- the report ---- */

static void draw_map(const struct ovol *o, const long *st, const long *sz, int n)
{
    enum { COLS = 64, ROWS = 4, NB = COLS * ROWS };
    long occ[NB], span = o->T - o->D, upb = (span + NB - 1) / NB, b, s, e, lo, hi, x, y;
    int i, r, c;

    memset(occ, 0, sizeof occ);
    for (i = 0; i < n; i++) {
        s = st[i] - o->D;
        e = s + sz[i];
        for (b = s / upb; b <= (e - 1) / upb && b < NB; b++) {
            lo = b * upb;
            hi = lo + upb;
            x = s > lo ? s : lo;
            y = e < hi ? e : hi;
            if (y > x)
                occ[b] += y - x;
        }
    }
    for (r = 0; r < ROWS; r++) {
        printf("    |");
        for (c = 0; c < COLS; c++) {
            long cap, pct;

            b = (long)r * COLS + c;
            cap = span - b * upb < upb ? span - b * upb : upb;
            if (cap <= 0) {
                putchar(' ');
                continue;
            }
            pct = occ[b] * 100 / cap;
            putchar(occ[b] == 0 ? '.' : pct >= 100 ? '#' : pct >= 67 ? '=' : pct >= 34 ? '-' : ',');
        }
        printf("|\n");
    }
    printf("     # full   = - , partly used   . free   (1 mark = %ld %ss)\n", upb, o->bmode ? "byte" : "word");
}

static void report_layout(const struct ovol *o, const long *st, const long *sz, int n, const char *label)
{
    int idx[NENTRIES];
    long nh, fr, lg;
    char a[32], b[32];
    struct sim s;

    scan_files(st, sz, n, idx);
    nh = scan_holes(st, sz, n, idx, o->D, o->T, NULL, NULL, &fr, &lg);
    comma(fr, a);
    comma(lg, b);
    printf("  %-7s %d file(s), %s %ss free in %ld gap(s), largest %s, scattered %d%%\n", label, n, a,
           o->bmode ? "byte" : "word", nh, b, scattered(fr, lg));
    simulate(st, sz, n, o->D, o->T, &s);
    comma(s.units, a);
    if (o->ss)
        printf("          (DEFRAG leaves compressed volumes alone; on an uncompressed one it would ");
    else
        printf("          DEFRAG would ");
    if (s.result == 1 && s.moves == 0)
        printf("have nothing to do");
    else if (s.result == 1)
        printf("move %d file(s) (%d stepping aside), %s %ss", s.moves, s.asides, a, o->bmode ? "byte" : "word");
    else
        printf("get stuck after %d move(s): no gap holds the next file", s.moves);
    printf(o->ss ? ")\n" : "\n");
    if (opt_map)
        draw_map(o, st, sz, n);
}

static void vol_title(const struct image *im, const struct ovol *o)
{
    char nm[16], a[32];

    vol_name(im, o->v.num, nm);
    comma(o->v.len, a);
    printf("%s", nm);
    if (o->v.part >= 0)
        printf(" (table entry %d, words %ld..%ld)", o->v.part + 1, o->v.base, o->v.base + o->v.len - 1);
    printf(" %s words", a);
    if (!o->why[0])
        printf(", %s%s", o->bmode ? "byte-addressed" : "word-addressed", o->ss ? ", compressed (SPACESAVE)" : "");
    printf("\n");
}

/* the entries that hold data, in directory order: their numbers, starts, sizes */
static int data_entries(const struct ovol *o, int *ent, long *st, long *sz)
{
    int i, n = 0;

    for (i = 0; i < NENTRIES; i++)
        if (holds_data(o, i)) {
            ent[n] = i;
            st[n] = o->e[i].start;
            sz[n] = o->e[i].size;
            n++;
        }
    return n;
}

/* DEFRAG's sound_volume: 1 when every entry with data lies in the volume and none overlap */
static int sound(const struct ovol *o)
{
    int ent[NENTRIES], idx[NENTRIES], i, n;
    long st[NENTRIES], sz[NENTRIES];

    for (i = 0; i < NENTRIES; i++)
        if (o->e[i].path[0] != '\0' && o->e[i].size > 0 && !holds_data(o, i))
            return 0;
    n = data_entries(o, ent, st, sz);
    scan_files(st, sz, n, idx);
    for (i = 0; i + 1 < n; i++)
        if (st[idx[i + 1]] < st[idx[i]] + sz[idx[i]])
            return 0;
    return 1;
}

/* ---- the new layout ---- */

/* new starts for the n files (st/sz in directory order); 0 when there is nothing to scatter */
static int plan(const struct ovol *o, const long *st, const long *sz, int n, long *nst)
{
    int order[NENTRIES], slot[NENTRIES], idx[NENTRIES], i, j, t, k;
    long used = 0, F, G, gap[NENTRIES], pos;
    unsigned long long wsum = 0, w[NENTRIES];

    for (i = 0; i < n; i++)
        used += sz[i];
    F = o->T - o->D - used;
    if (n == 0 || F <= 0)
        return 0;
    scan_files(st, sz, n, idx);
    for (i = 0; i < n; i++)
        order[i] = idx[i];
    if (opt_order == 0) {
        for (i = n - 1; i > 0; i--) {
            j = (int)(rnd() % (uint32_t)(i + 1));
            t = order[i];
            order[i] = order[j];
            order[j] = t;
        }
    } else if (opt_order == 1) {
        for (i = 0; i < n; i++)
            order[i] = idx[n - 1 - i];
    }
    k = opt_gaps < 0 || opt_gaps > n ? n : opt_gaps;
    for (i = 0; i < n; i++)
        slot[i] = i;
    for (i = 0; i < k; i++) {           /* the first k of a shuffle: the files that get a gap below */
        j = i + (int)(rnd() % (uint32_t)(n - i));
        t = slot[i];
        slot[i] = slot[j];
        slot[j] = t;
    }
    G = (long)((long long)F * cur_scatter / 100);
    if (G < k)
        k = (int)G;                     /* at least a unit a gap */
    for (i = 0; i < n; i++)
        gap[i] = 0;
    for (i = 0; i < k; i++) {
        unsigned long long r = 1 + rnd() % 32;

        w[i] = r * r;                   /* 1..1024: a few big gaps, many small ones */
        wsum += w[i];
    }
    for (i = 0; i < k; i++) {
        long g = (long)(((unsigned long long)(G - k)) * w[i] / (wsum ? wsum : 1)) + 1;

        gap[slot[i]] = g;
    }
    pos = o->D;
    for (i = 0; i < n; i++) {
        pos += gap[i];
        nst[order[i]] = pos;
        pos += sz[order[i]];
    }
    if (pos > o->T)
        die("internal error: the layout does not fit%s", "");
    return 1;
}

/* ---- a check: the image after against the image before ---- */

/* 1 when `after` holds what `before` does, files moved being the only change in the volumes in `done` */
static int same_but_places(const struct image *before, const struct image *after, const int *done, char *why)
{
    struct vol va[DOS_VOLUMES], vb[DOS_VOLUMES];
    int na, nb, pa, pb, i, k;
    long w;
    struct ovol *oa, *ob;
    unsigned char *inside;

    if (before->nw != after->nw || before->had_hdr != after->had_hdr ||
        (before->had_hdr && memcmp(before->hdr, after->hdr, IMG_HDR) != 0)) {
        strcpy(why, "the image's size or header changed");
        return 0;
    }
    na = find_volumes(before, va, &pa);
    nb = find_volumes(after, vb, &pb);
    if (na != nb || pa != pb) {
        strcpy(why, "the partition layout changed");
        return 0;
    }
    inside = (unsigned char *)xmalloc((size_t)before->nw);
    oa = (struct ovol *)xmalloc(sizeof *oa);
    ob = (struct ovol *)xmalloc(sizeof *ob);
    for (i = 0; i < na; i++) {
        if (va[i].base != vb[i].base || va[i].len != vb[i].len) {
            strcpy(why, "the partition layout changed");
            return 0;
        }
        if (!done[i])
            continue;
        if (!open_volume(before, &va[i], oa) || !open_volume(after, &vb[i], ob) || oa->ss != ob->ss ||
            oa->bmode != ob->bmode || oa->words != ob->words) {
            sprintf(why, "volume %d does not open as before", i + 1);
            return 0;
        }
        for (k = 0; k < NENTRIES; k++) {
            struct ent *x = &oa->e[k], *y = &ob->e[k];

            if (strcmp(x->path, y->path) != 0 || x->size != y->size || x->crc != y->crc ||
                (!holds_data(oa, k) && x->start != y->start) || holds_data(oa, k) != holds_data(ob, k)) {
                sprintf(why, "volume %d, entry %d (%s) is not what it was", i + 1, k, x->path);
                return 0;
            }
        }
        if (!sound(ob)) {
            sprintf(why, "volume %d has overlapping files", i + 1);
            return 0;
        }
        /* the header and the directory, start words aside */
        for (w = 0; w < (oa->bmode ? BDATA_START : DATA_START); w++) {
            int is_start = 0;

            if (w >= DIR_START) {
                long per = oa->bmode ? BENTRY_WORDS : ENTRY_WORDS;

                is_start = (w - DIR_START) % per == (oa->bmode ? 16 : PATH_CHARS) &&
                           holds_data(oa, (int)((w - DIR_START) / per));
            }
            if (!is_start && oa->win[w] != ob->win[w]) {
                sprintf(why, "volume %d: a header or directory word changed", i + 1);
                return 0;
            }
        }
        /* checked above through the V32DFS view; of a compressed volume only its own header (words 0..23)
         * must stay word for word, the rest is the packed data */
        for (w = oa->ss ? 24 : 0; w < va[i].len; w++)
            inside[va[i].base + w] = 1;
        close_volume(oa);
        close_volume(ob);
    }
    for (w = 0; w < before->nw; w++)
        if (!inside[w] && before->w[w] != after->w[w]) {
            sprintf(why, "word %ld, outside the volumes worked on, changed", w);
            return 0;
        }
    free(inside);
    free(oa);
    free(ob);
    return 1;
}

/* ---- scatter one volume of `out` (a copy of `in`); 1 it changed ---- */

static int scatter_volume(const struct image *in, struct image *out, const struct vol *v)
{
    struct ovol *o = (struct ovol *)xmalloc(sizeof *o);
    int ent[NENTRIES], n, i, tries, scat;
    long st[NENTRIES], sz[NENTRIES], nst[NENTRIES], u, k;
    uint32_t **data;
    struct sim s;
    unsigned long seed = opt_seed;

    if (!open_volume(in, v, o)) {
        vol_title(in, o);
        printf("  skipped: %s\n", o->why);
        free(o);
        return 0;
    }
    vol_title(in, o);
    if (!sound(o)) {
        printf("  skipped: it has damaged entries (files outside the volume, or on the same units): "
               "run CHKDSK /F on it first\n");
        close_volume(o);
        free(o);
        return 0;
    }
    n = data_entries(o, ent, st, sz);
    report_layout(o, st, sz, n, "before:");
    if (opt_analyse) {
        close_volume(o);
        free(o);
        return 0;
    }
    /* a layout DEFRAG can finish: another seed, then less scattered, until one is found */
    for (scat = opt_scatter;; scat = scat > 10 ? scat - 10 : scat / 2) {
        cur_scatter = scat;
        for (tries = 0, seed = opt_seed; tries < 100; tries++, seed++) {
            seed_rng(seed);
            if (!plan(o, st, sz, n, nst)) {
                printf("  nothing to scatter (%s)\n", n == 0 ? "no files" : "no free space");
                close_volume(o);
                free(o);
                return 0;
            }
            simulate(nst, sz, n, o->D, o->T, &s);
            if (s.result == 1 || opt_allow_stuck)
                break;
        }
        if (tries < 100)
            break;
        if (scat <= 1) {
            printf("  left as it is: DEFRAG would get stuck on every scattered layout tried (the free space is\n"
                   "  smaller than its biggest files); free some space, or use --allow-stuck\n");
            close_volume(o);
            free(o);
            return 0;
        }
    }
    if (seed != opt_seed || scat != opt_scatter)
        printf("  (seed %lu, scatter %d%%: DEFRAG would get stuck on the layouts tried before)\n", seed, scat);

    /* the files, out of the way, then the data area cleared and the files put back where planned */
    data = (uint32_t **)xmalloc(sizeof(uint32_t *) * (size_t)(n ? n : 1));
    for (i = 0; i < n; i++) {
        data[i] = (uint32_t *)xmalloc((size_t)sz[i] * 4);
        for (u = 0; u < sz[i]; u++)
            data[i][u] = get_unit(o, st[i] + u);
    }
    for (k = o->bmode ? o->D / 4 : o->D; k < o->words; k++)
        o->win[k] = 0;
    for (i = 0; i < n; i++) {
        for (u = 0; u < sz[i]; u++)
            put_unit(o, nst[i] + u, data[i][u]);
        o->win[ent_tail(o, ent[i])] = (uint32_t)nst[i];
        free(data[i]);
    }
    free(data);
    if (opt_verbose) {
        for (i = 0; i < n; i++)
            printf("    %-40s %9ld %ss  at %9ld -> %9ld\n", o->e[ent[i]].path, sz[i], o->bmode ? "byte" : "word",
                   st[i], nst[i]);
    }
    report_layout(o, nst, sz, n, "after:");

    if (o->ss) {
        struct ss_vol sv;
        long b, nblk;
        int ratio;

        memset(&sv, 0, sizeof sv);
        ssbase = out->w + v->base;
        if (!ss_open(&sv, (int)v->len))
            die("the compressed volume is damaged%s", "");
        nblk = sv.nblk;
        ss_close(&sv);
        ratio = ss_ratio_of(v->len, nblk);
        memset(&sv, 0, sizeof sv);
        if (!ss_make(&sv, (int)v->len, ratio) || sv.nblk != nblk)
            die("cannot lay the compressed volume out again%s", "");
        if (!ss_open(&sv, (int)v->len))
            die("the compressed volume is damaged%s", "");
        for (b = 0; b < nblk; b++)
            if (!ss_write(&sv, (int *)&o->win[b * SS_B], (int)(b * SS_B), SS_B))
                die("the files no longer fit the compressed volume in this layout (it compresses less): "
                    "try a smaller --scatter or fewer --gaps; nothing was written%s", "");
        if (!ss_sync(&sv))
            die("the files no longer fit the compressed volume in this layout: nothing was written%s", "");
        ss_close(&sv);
    } else {
        memcpy(out->w + v->base, o->win, (size_t)v->len * 4);
    }
    close_volume(o);
    free(o);
    return 1;
}

/* ---- --compare ---- */

static int ent_cmp(const void *a, const void *b)
{
    return strcmp(((const struct ent *)a)->path, ((const struct ent *)b)->path);
}

static int compare(const char *pa, const char *pb)
{
    struct image A, B;
    struct vol va[DOS_VOLUMES], vb[DOS_VOLUMES];
    int na, nb, xa, xb, i, k, diff = 0, files = 0;
    struct ovol *oa = (struct ovol *)xmalloc(sizeof *oa), *ob = (struct ovol *)xmalloc(sizeof *ob);
    struct ent ea[NENTRIES], eb[NENTRIES];
    int ca, cb, ia, ib;
    char nm[16];

    if (!load_image(&A, pa, 0) || !load_image(&B, pb, 0))
        return 1;
    na = find_volumes(&A, va, &xa);
    nb = find_volumes(&B, vb, &xb);
    if (na < 0 || nb < 0) {
        printf("a partition table is damaged\n");
        return 1;
    }
    if (na != nb) {
        printf("different layouts: %d volume(s) and %d\n", na, nb);
        return 1;
    }
    for (i = 0; i < na; i++) {
        int okA = open_volume(&A, &va[i], oa), okB = open_volume(&B, &vb[i], ob);

        vol_name(&A, i + 1, nm);
        if (!okA || !okB) {
            if (okA != okB) {
                printf("%s usable in only one of them (%s)\n", nm, okA ? ob->why : oa->why);
                diff++;
            }
            continue;
        }
        ca = cb = 0;
        for (k = 0; k < NENTRIES; k++) {
            if (oa->e[k].path[0])
                ea[ca++] = oa->e[k];
            if (ob->e[k].path[0])
                eb[cb++] = ob->e[k];
        }
        qsort(ea, (size_t)ca, sizeof ea[0], ent_cmp);
        qsort(eb, (size_t)cb, sizeof eb[0], ent_cmp);
        ia = ib = 0;
        while (ia < ca || ib < cb) {
            int c = ia >= ca ? 1 : ib >= cb ? -1 : strcmp(ea[ia].path, eb[ib].path);

            if (c < 0) {
                printf("%s%s only in %s\n", nm, ea[ia++].path, pa);
                diff++;
            } else if (c > 0) {
                printf("%s%s only in %s\n", nm, eb[ib++].path, pb);
                diff++;
            } else {
                if (ea[ia].size != eb[ib].size || (ea[ia].size > 0 && ea[ia].crc != eb[ib].crc)) {
                    printf("%s%s differs\n", nm, ea[ia].path);
                    diff++;
                }
                if (ea[ia].size >= 0)
                    files++;
                ia++;
                ib++;
            }
        }
        close_volume(oa);
        close_volume(ob);
    }
    if (diff == 0)
        printf("same files: %d file(s) in %d volume(s)\n", files, na);
    else
        printf("%d difference(s)\n", diff);
    return diff ? 1 : 0;
}

/* ---- main ---- */

static void usage(void)
{
    fprintf(stderr,
            "usage: v32frag [options] IMAGE       scatter the files of a V32DOS volume, for DEFRAG\n"
            "       v32frag -n [options] IMAGE    only look\n"
            "       v32frag --compare A B         do two images hold the same files?\n"
            "options: -p N|all  -o OUT  --no-backup  --seed N  --scatter PCT  --gaps N\n"
            "         --order shuffle|reverse|keep  --allow-stuck  --card|--disk  -m  -v\n");
    exit(1);
}

int main(int argc, char **argv)
{
    const char *img = NULL, *cmpb = NULL;
    int i, n, parted, changed = 0, cmp = 0;
    struct image in, out, back;
    struct vol v[DOS_VOLUMES];
    int done[DOS_VOLUMES];
    char tmp[4096], why[200], *dst;

    crc_init();
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];

#define NEXT() (i + 1 < argc ? argv[++i] : (usage(), ""))
        if (strcmp(a, "-p") == 0) {
            a = NEXT();
            if (strcmp(a, "all") == 0 || strcmp(a, "ALL") == 0)
                opt_all = 1;
            else if ((opt_part = atoi(a)) < 1 || opt_part > DOS_VOLUMES)
                die("-p takes 1 to 8, or all%s", "");
        } else if (strcmp(a, "-o") == 0)
            opt_out = NEXT();
        else if (strcmp(a, "-n") == 0)
            opt_analyse = 1;
        else if (strcmp(a, "-m") == 0)
            opt_map = 1;
        else if (strcmp(a, "-v") == 0)
            opt_verbose = 1;
        else if (strcmp(a, "--no-backup") == 0)
            opt_nobackup = 1;
        else if (strcmp(a, "--allow-stuck") == 0)
            opt_allow_stuck = 1;
        else if (strcmp(a, "--card") == 0)
            force_kind = 1;
        else if (strcmp(a, "--disk") == 0)
            force_kind = 2;
        else if (strcmp(a, "--seed") == 0)
            opt_seed = strtoul(NEXT(), NULL, 10);
        else if (strcmp(a, "--scatter") == 0) {
            opt_scatter = atoi(NEXT());
            if (opt_scatter < 1 || opt_scatter > 99)
                die("--scatter takes 1 to 99%s", "");
        } else if (strcmp(a, "--gaps") == 0) {
            opt_gaps = atoi(NEXT());
            if (opt_gaps < 1)
                die("--gaps takes 1 or more%s", "");
        } else if (strcmp(a, "--order") == 0) {
            a = NEXT();
            if (strcmp(a, "shuffle") == 0)
                opt_order = 0;
            else if (strcmp(a, "reverse") == 0)
                opt_order = 1;
            else if (strcmp(a, "keep") == 0)
                opt_order = 2;
            else
                die("--order takes shuffle, reverse or keep, not '%s'", a);
        } else if (strcmp(a, "--compare") == 0)
            cmp = 1;
        else if (a[0] == '-' && a[1] != '\0')
            usage();
        else if (img == NULL)
            img = a;
        else if (cmp && cmpb == NULL)
            cmpb = a;
        else
            usage();
#undef NEXT
    }
    if (cmp) {
        if (img == NULL || cmpb == NULL)
            usage();
        return compare(img, cmpb);
    }
    if (img == NULL)
        usage();
    if (!load_image(&in, img, 0))
        return 1;
    n = find_volumes(&in, v, &parted);
    printf("%s: %s, %s\n", img, in.card ? "memory card" : "host disk",
           n < 0 ? "partitioned, the table is damaged" : parted ? "partitioned" : "one volume");
    if (n <= 0)
        die("no volume to work on%s", "");
    if (!opt_all && opt_part > n)
        die("there is no volume with that number (see: v32frag -n -p all IMAGE)%s", "");
    out = in;
    out.w = (uint32_t *)xmalloc((size_t)in.nw * 4);
    memcpy(out.w, in.w, (size_t)in.nw * 4);
    for (i = 0; i < n; i++) {
        done[i] = 0;
        if (!opt_all && i + 1 != opt_part)
            continue;
        done[i] = scatter_volume(&in, &out, &v[i]);
        changed |= done[i];
    }
    if (opt_analyse || !changed) {
        if (!opt_analyse)
            printf("nothing changed; %s not written\n", opt_out ? opt_out : img);
        return 0;
    }

    /* check it in memory, then on the file, before it replaces anything */
    if (!same_but_places(&in, &out, done, why))
        die("internal check failed, nothing written: %s", why);
    dst = (char *)(opt_out ? opt_out : img);
    if (strlen(dst) + 8 >= sizeof tmp)
        die("path too long: '%s'", dst);
    sprintf(tmp, "%s.tmp", dst);
    if (!write_image(&out, tmp)) {
        remove(tmp);
        die("cannot write '%s'", tmp);
    }
    if (!load_image(&back, tmp, 0) || !same_but_places(&in, &back, done, why)) {
        remove(tmp);
        die("the written file does not read back right, nothing replaced: %s", why);
    }
    if (!opt_out && !opt_nobackup) {
        char bak[4096];

        sprintf(bak, "%s.bak", img);
        if (file_exists(bak))
            printf("%s is there already: kept as it is (it is older than this run)\n", bak);
        else if (!copy_file(img, bak)) {
            remove(tmp);
            die("cannot make the backup '%s', nothing replaced", bak);
        } else
            printf("the original is kept as %s\n", bak);
    }
    if (rename(tmp, dst) != 0 && (remove(dst), rename(tmp, dst) != 0))   /* Windows: not over a file */
        die("cannot replace '%s' (the new image is in its .tmp)", dst);
    printf("written: %s (checked: every file reads back the same)\n", dst);
    return 0;
}
