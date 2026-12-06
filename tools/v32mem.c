/* ****************************************************************************
 *  v32mem.c -- a host-side tool for V32DOS memory card images.
 *
 *  The V32DOS shell keeps its files on the Vircon32 memory card with the
 *  layout written by its own fs.c (dfs_format):
 *
 *    words 0..19    the game signature: "V32DOS DISK V1", zero padded
 *    words 20, 21   magic ("V3DF") and format version (1)
 *    words 22, 23   reserved
 *    words 24..     the directory: 192 entries of 65 words: the file's full
 *                  path (63 words, one character per word, NUL padded),
 *                  then its start word, then its size in words. A size of
 *                  -1 is a directory; an empty path is a free entry.
 *    then           the files, each one contiguous run of words, first fit
 *
 *  On the host the card is a "V32-MEMC" image file: an 8-byte header
 *  ("V32-MEMC", no fields read) followed by 262144 little-endian words
 *  (1048576 bytes). Raw headerless images of exactly 1048576 bytes are
 *  accepted too and are written back the same way.
 *
 *  Text files are stored one byte per word, the V32DOS convention, so
 *  insert/extract convert between host bytes and card words (by default
 *  insert also strips CR characters from text: cards carry LF only).
 *
 *  A card prepared with V32DOS's BYTEADDR.SYS driver is "version 2" (header
 *  word 21 = 2): four bytes to a word, the directory packed too (18 words
 *  per entry: the path in 16, then start and size), start and size counted
 *  in BYTES, the data area beginning at byte 4 * (24 + 192 * 18). v32mem
 *  recognizes either version by itself; `format --byteaddr` makes a
 *  version 2 card (plain `format` still makes the word-addressed kind).
 *
 *  Build:   cc -O2 -o v32mem v32mem.c
 *
 *  Usage:
 *    v32mem list                        list the memory cards in the cards
 *                                       directory, with their state
 *    v32mem list    IMAGE [path]        list the card (or one directory)
 *    v32mem insert  IMAGE HOST DOS      put HOST on the card as DOS path
 *    v32mem extract IMAGE DOS HOST      copy a card file out to the host
 *    v32mem delete  IMAGE DOS           remove a file (or an empty dir)
 *    v32mem format  IMAGE [--byteaddr]  blank card as a fresh V32DOS disk
 *                                       (--byteaddr: four bytes to a word)
 *
 *  Paths are DOS style, case-insensitive, stored upper case: \BASIC\X.BAS.
 *  A leading M:, MEM: or MEMCARD: is accepted and ignored; a trailing
 *  separator, or a path that names an existing directory, means "into
 *  that directory" and the host file's base name is used. Parent
 *  directories are created as needed (mkdir -p semantics), like V32DOS.
 *  The flag -b (anywhere) inserts raw bytes: no CR stripping. -t always strips CR. With neither, a
 *  file that holds a NUL byte (a module, a story file, an image) is taken as binary and inserted raw;
 *  a file without one is text and loses its CRs.
 *
 *  IMAGE may be a plain card name: it is looked up in the emulator's cards
 *  directory, /usr/local/Vircon32/Emulator/cards (override it with the
 *  environment variable V32MEM_CARDS), trying NAME and NAME.memc there, then
 *  NAME in the current directory. An IMAGE with a path in it (./card.memc,
 *  ~/cards/x.memc, C:\x.memc) is used exactly as given. `format` of a name
 *  that does not exist yet creates NAME.memc in the cards directory.
 *
 *  PARTITIONED CARDS (header version 4, FDISK's P in V32DOS; docs/BOOT.md):
 *  the BIOS's settings block is words 24..87; words 22 and 23 point at a
 *  boot sector, 88..4183, whose 16-entry table lists V32DFS volumes (the
 *  first four become MEM:, MEM2:, MEM3:, MEM4: in V32DOS) and the v32dev
 *  mailbox (the card's last 16384 words), and which can carry a boot image
 *  for the BIOS. list/insert/extract/delete work on one
 *  volume, the first by default, another with -p N (1-4):
 *
 *    v32mem parts     IMAGE             the layout: partitions, boot image
 *    v32mem partition IMAGE N [--byteaddr]
 *    (a volume compressed by SPACESAVE.SYS is unpacked for every command and packed again
 *    on save: see docs/SPACESAVE.md)
 *    v32mem partition IMAGE SIZE,SIZE.. [--byteaddr]
 *                      a size may end in B (that volume is byte-addressed) or W
 *                      (word-addressed): 64K,*B,32KW; --byteaddr is the default for
 *                      the volumes with neither
 *                                       N = 0: one plain volume, 1-4: a boot
 *                                       area and N equal volumes. Or the size
 *                                       of each volume: 64K,*,32K (K = 1024
 *                                       words; * or nothing: an equal share of
 *                                       the rest; at least 16K each). All
 *                                       files are lost; a boot image and the
 *                                       BIOS settings are kept
 *    v32mem sys       IMAGE BOOTFILE    install a boot image (v32mod -b)
 *    v32mem sys       IMAGE -r          remove it
 *    v32mem format    IMAGE -p N        format one volume of a partitioned card
 *
 *  The last 16384 words of the card belong to v32dev's mailbox: never
 *  written here.
 *
 *  The card is edited offline: close the image in the emulator first.
 * ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <dirent.h>

/* ---- the V32DOS on-card format, mirroring V32DOS.c and src/fs.c ---- */

#ifndef CARD_WORDS
#define CARD_WORDS   262144L                 /* CARD_WORDS in mod/dosapi.h; -DCARD_WORDS=n makes a larger
                                        image, for a ROM volume (V32BIOS's tools/mkromvol.sh) */
#endif
#define CARD_V32DEV  16384L                  /* v32dev's mailbox at the end */
#define CARD_USABLE  (CARD_WORDS - CARD_V32DEV)
#define DFS_VERSION_PART 4                   /* a partitioned card */
#define SET_START    24                      /* the BIOS's settings block */
#define SET_WORDS    64
#define SET_MAGIC    0x43323356u             /* "V32C" */
#define BOOT_START   (SET_START + SET_WORDS)
#define BOOT_AREA    4096
#define BOOT_HEADER  136
#define BOOT_MAGIC   0x42323356u             /* "V32B" */
#define BOOT_FIXED   1
#define BOOT_RELOC   2
#define BOOT_PARTS   16
#define DOS_VOLUMES  4                       /* V32DOS mounts this many */
#define BOOT_PART_AT 8
#define BOOT_PART_WORDS 8
#define PART_DFS     1
#define PART_BOOT    3                      /* a boot image area (BOOT_IMG_HEADER words, then the payload) */
#define BOOT_IMG_HEADER 8
#define PART_NIX     4                      /* a v32nix volume: not V32DFS, left blank, never mounted (docs/PROPOSAL-V32NIX.md VN-1) */
#define PART_BOOT_MIN 1024
#define PART_V32DEV  2
#define PART_MIN     16384L
#define PART_FIRST   (BOOT_START + BOOT_AREA)
#define MOD_MAGIC    0x4D323356u             /* a module file, "V32M" */
#define MOD_KIND_BOOT 3
#define SIG_WORDS    20                      /* the game signature */
#define DIR_START    24                      /* DFS_DIR_START */
#define NENTRIES     192                     /* DFS_ENTRIES */
#define PATH_CHARS   63                      /* DOS_MAX_PATH */
#define ENTRY_WORDS (PATH_CHARS + 2)         /* DFS_ENTRY_WORDS */
#define DATA_START   (DIR_START + (long)NENTRIES * ENTRY_WORDS)   /* 12504 */
#define DFS_MAGIC    0x56334446u             /* "V3DF": must equal DFS_MAGIC in src/fs.c */
#define DFS_VERSION  1
#define DFS_VERSION_BYTE 2                   /* BYTEADDR.SYS */
#define BENTRY_WORDS 18                      /* DFS_BENTRY_WORDS: 16 of path, start, size */
#define BDATA_START  (DIR_START + (long)NENTRIES * BENTRY_WORDS)  /* in words: 3480 */
#define CARD_SIG     "V32DOS DISK V1"

/* ---- compressed volumes (SPACESAVE.SYS, mod/ss_core.h) ----
 * A compressed volume is unpacked into the window when it is selected and
 * packed again when the image is saved, so every command works on it as on
 * any other volume. */

#define DFS_VERSION_SPACE 5

static uint32_t *ssbase;                    /* the first word of the compressed volume */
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
/* ss_core.h is shared with the module; this tool leaves two of its helpers unused */
static void __attribute__((unused)) ss_helpers_unused(void) { (void)ss_lwords; (void)ss_free_estimate; }

/* ---- the host image file ---- */

#define IMG_MAGIC  "V32-MEMC"
#define IMG_HDR    8L
#define IMG_BYTES  (CARD_WORDS * 4L)         /* 1048576 */

#ifndef WIN_WORDS
#define WIN_WORDS   (1L << 21)                /* a window: a volume, or the volume inside a compressed one
                                                 (a 4:1 byte-addressed compressed volume holds more than 1M words) */
#endif
static uint32_t card[WIN_WORDS];            /* the volume being worked on (a window) */
static uint32_t full[CARD_WORDS];           /* the whole card */
static long pbase, span_words = CARD_USABLE; /* the window: where, how long */
static int window_active;                   /* card[] is a copy of full[pbase..] */
static int part_n;                          /* -p N: the volume wanted, 0 = first */
static const char *img_path;
static int had_header;                      /* image had the 8-byte header */
static int bmode;                           /* the card is version 2 (bytes) */
static int win_ss;                          /* the window is the volume inside a compressed one */
static long win_phys;                       /* ...and the compressed volume is this long */

/* the units start, size and the data area are counted in: words on a
 * version 1 card, bytes on a version 2 one */
static long data_start(void) { return bmode ? BDATA_START * 4 : DATA_START; }
static long total_units(void) { return bmode ? span_words * 4 : span_words; }
static char unit_letter(void) { return bmode ? 'b' : 'w'; }

static uint32_t get_unit(long u)
{
    return bmode ? (card[u >> 2] >> ((u & 3) * 8)) & 0xFF : card[u];
}

static void put_unit(long u, uint32_t v)
{
    if (!bmode) {
        card[u] = v;
        return;
    }
    card[u >> 2] = (card[u >> 2] & ~(0xFFu << ((u & 3) * 8))) |
                   ((v & 0xFF) << ((u & 3) * 8));
}

static void die(const char *msg, const char *arg)
{
    fprintf(stderr, "v32mem: ");
    fprintf(stderr, msg, arg);
    fprintf(stderr, "\n");
    exit(1);
}

static void die_num(const char *msg, long n)
{
    fprintf(stderr, "v32mem: ");
    fprintf(stderr, msg, n);
    fprintf(stderr, "\n");
    exit(1);
}

/* ---- directory entries, in the card's own words -------------------------- */

static long ent_base(int i)
{
    return DIR_START + (long)i * (bmode ? BENTRY_WORDS : ENTRY_WORDS);
}

/* where the start and size words of entry i are (after the path) */
static long ent_tail(int i)
{
    return ent_base(i) + (bmode ? 16 : PATH_CHARS);
}

static void get_path(int i, char *out)
{
    long w = ent_base(i);
    int k;

    for (k = 0; k < PATH_CHARS; k++) {
        uint32_t c = bmode ? (card[w + (k >> 2)] >> ((k & 3) * 8)) & 0xFF
                           : card[w + k] & 0xFF;
        if (c == 0)
            break;
        out[k] = (char)c;
    }
    out[k] = '\0';
}

static void set_path(int i, const char *s)
{
    long w = ent_base(i);
    size_t len = strlen(s);
    int k;

    if (len > PATH_CHARS - 1)
        len = PATH_CHARS - 1;               /* cannot happen: canon guards */
    if (bmode) {
        for (k = 0; k < 16; k++)
            card[w + k] = 0;
        for (k = 0; k < (int)len; k++)
            card[w + (k >> 2)] |= (uint32_t)(uint8_t)s[k] << ((k & 3) * 8);
        return;
    }
    for (k = 0; k < PATH_CHARS; k++)
        card[w + k] = (k < (int)len) ? (uint8_t)s[k] : 0;
}

static int ent_start(int i)
{
    return (int)card[ent_tail(i)];
}

static int ent_size(int i)
{
    return (int)card[ent_tail(i) + 1];
}

static void set_ent(int i, int start, int size)
{
    card[ent_tail(i)] = (uint32_t)start;
    card[ent_tail(i) + 1] = (uint32_t)size;
}

static int free_entry(int i)
{
    char p[PATH_CHARS + 1];

    get_path(i, p);
    return p[0] == '\0';
}

static int find_entry(const char *path)
{
    char p[PATH_CHARS + 1];
    int i;

    for (i = 0; i < NENTRIES; i++) {
        get_path(i, p);
        if (p[0] != '\0' && strcmp(p, path) == 0)
            return i;
    }
    return -1;
}

/* ---- image file IO -------------------------------------------------------- */

static void load_image(const char *path)
{
    FILE *f;
    unsigned char *body;
    long fsz = 0;
    int i;

    f = fopen(path, "rb");
    if (f == NULL)
        die("cannot open image '%s'", path);
    img_path = path;
    if (fseek(f, 0, SEEK_END) != 0 || (fsz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0)
        die("cannot read image '%s'", path);

    if (fsz == IMG_HDR + IMG_BYTES) {
        unsigned char hdr[IMG_HDR];

        if (fread(hdr, 1, IMG_HDR, f) != (size_t)IMG_HDR ||
            memcmp(hdr, IMG_MAGIC, IMG_HDR) != 0)
            die("'%s' has a corrupt V32-MEMC header", path);
        had_header = 1;
    } else if (fsz == IMG_BYTES) {
        had_header = 0;
    } else {
        die("unexpected image size for '%s' "
            "(expected 1048576 or 1048584 bytes)", path);
    }

    body = (unsigned char *)malloc(IMG_BYTES);
    if (body == NULL)
        die("out of memory", "");
    if (fread(body, 1, IMG_BYTES, f) != (size_t)IMG_BYTES)
        die("image '%s' is truncated", path);
    fclose(f);

    for (i = 0; i < CARD_WORDS; i++)
        full[i] = (uint32_t)body[i * 4] |
                  ((uint32_t)body[i * 4 + 1] << 8) |
                  ((uint32_t)body[i * 4 + 2] << 16) |
                  ((uint32_t)body[i * 4 + 3] << 24);
    free(body);
}

static void ss_pack_window(void)
{
    struct ss_vol v;
    long b, nblk;

    memset(&v, 0, sizeof v);
    ssbase = &full[pbase];
    if (!ss_open(&v, (int)win_phys))
        die("the compressed volume is damaged%s", "");
    nblk = v.nblk;
    ss_close(&v);
    memset(&v, 0, sizeof v);
    if (!ss_make(&v, (int)win_phys, (int)((nblk * SS_B + (win_phys - SS_HDR - nblk) / 2) /
                                             (win_phys - SS_HDR - nblk))) || v.nblk != nblk)
        die("cannot lay the compressed volume out again%s", "");
    if (!ss_open(&v, (int)win_phys))
        die("the compressed volume is damaged%s", "");
    for (b = 0; b < nblk; b++)
        if (!ss_write(&v, (int *)&card[b * SS_B], (int)(b * SS_B), SS_B))
            die("the files do not fit on the compressed volume (they compress less than before)%s", "");
    if (!ss_sync(&v))
        die("the files do not fit on the compressed volume (they compress less than before)%s", "");
    ss_close(&v);
}

static void save_image(void)
{
    char tmp[1024];
    FILE *f;
    unsigned char *body;
    int bad = 0;
    long i;

    if (strlen(img_path) + 5 >= sizeof(tmp))
        die("image path too long: '%s'", img_path);
    sprintf(tmp, "%s.tmp", img_path);
    f = fopen(tmp, "wb");
    if (f == NULL)
        die("cannot write '%s'", tmp);

    if (window_active && win_ss)            /* a compressed volume: packed again */
        ss_pack_window();
    else if (window_active)                 /* the volume goes back in place */
        memcpy(&full[pbase], card, (size_t)span_words * 4);
    body = (unsigned char *)malloc(IMG_BYTES);
    if (body == NULL)
        die("out of memory", "");
    for (i = 0; i < CARD_WORDS; i++) {
        uint32_t w = full[i];

        body[i * 4] = (unsigned char)(w & 0xFF);
        body[i * 4 + 1] = (unsigned char)((w >> 8) & 0xFF);
        body[i * 4 + 2] = (unsigned char)((w >> 16) & 0xFF);
        body[i * 4 + 3] = (unsigned char)((w >> 24) & 0xFF);
    }

    if (had_header && fwrite(IMG_MAGIC, 1, IMG_HDR, f) != (size_t)IMG_HDR)
        bad = 1;
    if (!bad && fwrite(body, 1, IMG_BYTES, f) != (size_t)IMG_BYTES)
        bad = 1;
    free(body);
    if (fclose(f) != 0)
        bad = 1;
    if (bad)
        die("write error on '%s'", tmp);
    remove(img_path);                       /* fine if it is not there */
    if (rename(tmp, img_path) != 0)
        die("cannot replace '%s'", img_path);
}

/* ---- partitions ------------------------------------------------------------ */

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

/* 1 if full[] is a partitioned V32DOS card (boot sector in order) */
static int is_partitioned(void)
{
    return sig_ours(full) && full[SIG_WORDS] == DFS_MAGIC &&
           full[SIG_WORDS + 1] == DFS_VERSION_PART &&
           full[22] == BOOT_START && full[23] >= BOOT_HEADER &&
           full[23] <= BOOT_AREA && full[BOOT_START] == BOOT_MAGIC;
}

/* the first word and length of the nth (1-based) DFS partition; 0 if none */
static int part_find(int n, long *base, long *len)
{
    int p, k = 0;

    for (p = 0; p < BOOT_PARTS; p++) {
        const uint32_t *e = &full[BOOT_START + BOOT_PART_AT + p * BOOT_PART_WORDS];

        if (e[0] != PART_DFS || e[1] < (uint32_t)(BOOT_START + full[23]) ||
            e[2] == 0 || (long)e[1] + (long)e[2] > CARD_USABLE)
            continue;
        k++;
        if (k == n) {
            *base = (long)e[1];
            *len = (long)e[2];
            return 1;
        }
    }
    return 0;
}

/* Work on one volume: card[] becomes a copy of it. A plain card is one
 * volume; a partitioned one has the first (or the -p N) partition. */
static void select_window(void)
{
    long base = 0, len = CARD_USABLE;

    if (is_partitioned()) {
        if (!part_find(part_n ? part_n : 1, &base, &len))
            die("the card has no partition %s (see: v32mem parts IMAGE)",
                part_n ? "with that number" : "at all");
    } else if (part_n > 1) {
        die("the card is not partitioned%s", "");
    }
    pbase = base;
    span_words = len;
    win_ss = 0;
    memset(card, 0, sizeof card);
    if (full[base + SIG_WORDS] == DFS_MAGIC && full[base + SIG_WORDS + 1] == DFS_VERSION_SPACE &&
        sig_ours(&full[base])) {
        struct ss_vol v;
        long b;

        memset(&v, 0, sizeof v);
        ssbase = &full[base];
        if (!ss_open(&v, (int)len))
            die("the compressed volume is damaged%s", "");
        if ((long)v.nblk * SS_B > WIN_WORDS)
            die_num("the compressed volume holds %ld logical words: more than v32mem can work on", (long)v.nblk * SS_B);
        for (b = 0; b < v.nblk; b++)
            ss_read(&v, (int *)&card[b * SS_B], (int)(b * SS_B), SS_B);
        win_ss = 1;
        win_phys = len;
        span_words = (long)v.nblk * SS_B;
        ss_close(&v);
    } else {
        memcpy(card, &full[base], (size_t)len * 4);
    }
    window_active = 1;
}

/* ---- the card as V32DOS must see it -------------------------------------- */

static int disk_ok(void)
{
    int i, blank = 1, ours = 1, ended = 0;

    for (i = 0; i < SIG_WORDS; i++) {
        int c = (int)(card[i] & 0xFF);
        int exp = 0;

        if (!ended) {
            exp = CARD_SIG[i];
            if (exp == 0)
                ended = 1;
        }
        if (c != 0)
            blank = 0;
        if (c != exp)
            ours = 0;
    }
    if (blank) {
        fprintf(stderr, "v32mem: the card is blank; run: "
                        "v32mem format <image>\n");
        return 0;
    }
    if (!ours) {
        fprintf(stderr, "v32mem: the card belongs to another program; "
                        "refusing to touch it\n");
        return 0;
    }
    if (card[SIG_WORDS] != DFS_MAGIC ||
        (card[SIG_WORDS + 1] != DFS_VERSION &&
         card[SIG_WORDS + 1] != DFS_VERSION_BYTE)) {
        fprintf(stderr, "v32mem: not a V32DOS disk (magic/version mismatch); "
                        "run: v32mem format <image>\n");
        return 0;
    }
    bmode = (card[SIG_WORDS + 1] == DFS_VERSION_BYTE);
    return 1;
}

static long words_used(void)
{
    long used = 0;
    int i;

    for (i = 0; i < NENTRIES; i++)
        if (!free_entry(i) && ent_size(i) > 0)
            used += ent_size(i);
    return used;
}

/* ---- paths ---------------------------------------------------------------- */

static int path_cat(char *out, const char *comp)
{
    if (strlen(out) + 1 + strlen(comp) >= PATH_CHARS)
        return 0;
    strcat(out, "\\");
    strcat(out, comp);
    return 1;
}

/* append a host base name, upper cased, as one DOS component */
static int cat_name(char *out, const char *name)
{
    char comp[PATH_CHARS];
    int n = 0;

    while (name[n] != '\0' && n < PATH_CHARS - 2) {
        comp[n] = (char)toupper((unsigned char)name[n]);
        n++;
    }
    comp[n] = '\0';
    if (n == 0)
        return 0;
    return path_cat(out, comp);
}

/* Canonical form: "" for the root, else "\A\B", upper case. Returns 0 on a
 * bad device prefix or an overlong path (with a message printed). */
static int canon(char *out, const char *in)
{
    char comp[PATH_CHARS];
    const char *p = in;
    int i = 0, n;

    out[0] = '\0';
    while (isalpha((unsigned char)p[i]))
        i++;
    if (i > 0 && p[i] == ':') {
        char dev[12];
        int k;

        if (i > 11) {
            fprintf(stderr, "v32mem: bad device prefix in '%s'\n", in);
            return 0;
        }
        for (k = 0; k < i; k++)
            dev[k] = (char)toupper((unsigned char)p[k]);
        dev[i] = '\0';
        if (strcmp(dev, "M") != 0 && strcmp(dev, "MEM") != 0 &&
            strcmp(dev, "MEMCARD") != 0) {
            fprintf(stderr, "v32mem: only M: (MEM:, MEMCARD:) is supported, "
                            "not '%s:'\n", dev);
            return 0;
        }
        p += i + 1;
    }

    while (*p) {
        n = 0;
        while (*p && *p != '\\' && *p != '/') {
            if (n >= PATH_CHARS - 2) {
                fprintf(stderr, "v32mem: path too long: '%s'\n", in);
                return 0;
            }
            comp[n++] = (char)toupper((unsigned char)*p++);
        }
        comp[n] = '\0';
        if (*p)
            p++;
        if (n == 0)
            continue;                       /* repeated or trailing slash */
        if (strcmp(comp, ".") == 0)
            continue;
        if (strcmp(comp, "..") == 0) {
            int l = (int)strlen(out);

            while (l > 0 && out[l - 1] != '\\')
                l--;
            if (l > 0)
                out[l - 1] = '\0';
            continue;
        }
        if (!path_cat(out, comp)) {
            fprintf(stderr, "v32mem: path too long: '%s'\n", in);
            return 0;
        }
    }
    return 1;
}

static const char *base_name(const char *host)
{
    const char *s = strrchr(host, '/');
    const char *s2 = strrchr(host, '\\');

    if (s2 != NULL && (s == NULL || s2 > s))
        s = s2;
    return (s != NULL) ? s + 1 : host;
}

static int make_parents(const char *path)
{
    char partial[PATH_CHARS + 1];
    int i, k, slot, found;

    for (k = 1; path[k]; k++) {
        if (path[k] != '\\')
            continue;
        memcpy(partial, path, (size_t)k);
        partial[k] = '\0';
        found = find_entry(partial);
        if (found >= 0) {
            if (ent_size(found) >= 0) {
                fprintf(stderr, "v32mem: '%s' exists as a file, "
                                "not a directory\n", partial);
                return 0;
            }
            continue;
        }
        slot = -1;
        for (i = 0; i < NENTRIES; i++)
            if (free_entry(i)) {
                slot = i;
                break;
            }
        if (slot < 0) {
            fprintf(stderr, "v32mem: directory full (192 entries)\n");
            return 0;
        }
        set_path(slot, partial);
        set_ent(slot, 0, -1);
    }
    return 1;
}

/* ---- commands ------------------------------------------------------------ */

static void put_header(uint32_t *base, int version)
{
    int i, ended = 0;

    for (i = 0; i < SIG_WORDS; i++) {
        base[i] = 0;
        if (!ended) {
            if (CARD_SIG[i] != '\0')
                base[i] = (uint8_t)CARD_SIG[i];
            else
                ended = 1;
        }
    }
    base[SIG_WORDS] = DFS_MAGIC;
    base[SIG_WORDS + 1] = (uint32_t)version;
    base[22] = 0;                           /* a volume has no boot sector */
    base[23] = 0;
}

/* Format the whole card (one plain volume), or with -p N that volume of a
 * partitioned card (select_window has made it card[]). */
static int cmd_format(int byteaddr)
{
    bmode = byteaddr;
    if (part_n == 0) {
        win_ss = 0;
        memset(full, 0, (size_t)CARD_USABLE * 4);   /* the BIOS's block stays */
        memset(card, 0, sizeof card);
        pbase = 0;
        span_words = CARD_USABLE;
        window_active = 1;
    } else {
        memset(card, 0, (size_t)span_words * 4);
    }
    put_header(card, byteaddr ? DFS_VERSION_BYTE : DFS_VERSION);
    /* the directory is empty */
    save_image();
    printf("Formatted %s%s as a V32DOS disk (%s-addressed): %ld free %ss\n",
           img_path, part_n ? " (one partition)" : "",
           byteaddr ? "byte" : "word",
           total_units() - data_start(), byteaddr ? "byte" : "word");
    return 0;
}

/* the first boot image area (type 3) of the table that lies where it should: its first word and length; 0 if none */
static int boot_area(long *base, long *len)
{
    int p;

    for (p = 0; p < BOOT_PARTS; p++) {
        const uint32_t *e = &full[BOOT_START + BOOT_PART_AT + p * BOOT_PART_WORDS];

        if (e[0] == PART_BOOT && e[1] >= (uint32_t)PART_FIRST && e[2] > BOOT_IMG_HEADER &&
            (long)e[1] + (long)e[2] <= CARD_USABLE) {
            *base = (long)e[1];
            *len = (long)e[2];
            return 1;
        }
    }
    return 0;
}

/* v32mem parts: the layout of the card */
static int cmd_parts(void)
{
    int p, n = 0;
    long base_a = 0, len_a = 0;
    const uint32_t *bs = &full[BOOT_START];

    if (!sig_ours(full) || full[SIG_WORDS] != DFS_MAGIC) {
        fprintf(stderr, "v32mem: not a V32DOS card\n");
        return 1;
    }
    if (!is_partitioned()) {
        printf("%s: one plain volume (%s-addressed), no boot area\n",
               img_path, full[SIG_WORDS + 1] == DFS_VERSION_BYTE ? "byte" : "word");
        return 0;
    }
    printf("%s: partitioned card; boot sector at word %d, %u words\n",
           img_path, BOOT_START, (unsigned)full[23]);
    for (p = 0; p < BOOT_PARTS; p++) {
        const uint32_t *e = &bs[BOOT_PART_AT + p * BOOT_PART_WORDS];
        long base, len;
        const char *dev = "";
        char name[64];

        if (e[0] == 0)
            continue;
        if (e[0] == PART_DFS) {
            n++;
            if (n == 1)
                snprintf(name, sizeof name, "MEM:  (-p 1)");
            else
                snprintf(name, sizeof name, "MEM%d: (-p %d)", n, n);
            dev = name;
        }
        base = (long)e[1];
        len = (long)e[2];
        if (e[0] == PART_V32DEV)
            dev = "(v32dev mailbox)";
        if (e[0] == PART_BOOT)
            dev = "(boot image area)";
        if (e[0] == PART_NIX)
            dev = "(v32nix volume)";
        printf("  table entry %d: type %u, words %ld..%ld (%ld words)  %s",
               p + 1, (unsigned)e[0], base, base + len - 1, len, dev);
        if (e[0] == PART_DFS && base + 22 < CARD_WORDS)
            printf("  [%s%s]",
                   full[base + SIG_WORDS + 1] == DFS_VERSION_BYTE ? "byte-addressed" :
                   full[base + SIG_WORDS + 1] == DFS_VERSION_SPACE ? "compressed" :
                   full[base + SIG_WORDS + 1] == DFS_VERSION ? "word-addressed" : "unformatted",
                   sig_ours(&full[base]) ? "" : ", not ours");
        printf("\n");
    }
    printf("  BIOS settings: %s\n", full[SET_START] == SET_MAGIC ? "saved" : "none yet");
    if (bs[3] == 0 && boot_area(&base_a, &len_a) && full[base_a] == BOOT_MAGIC && full[base_a + 3] > 0)
        printf("  boot image: %u words, version %u (%s), checksum %08x, in the boot image area\n",
               (unsigned)full[base_a + 3], (unsigned)full[base_a + 1],
               full[base_a + 1] == BOOT_RELOC ? "relocatable" : "fixed address",
               (unsigned)full[base_a + 5]);
    else if (bs[3] == 0)
        printf("  boot image: none\n");
    else
        printf("  boot image: %u words, version %u (%s), checksum %08x\n",
               (unsigned)bs[3], (unsigned)bs[1],
               bs[1] == BOOT_RELOC ? "relocatable" : "fixed address",
               (unsigned)bs[5]);
    return 0;
}

/* is volume i byte-addressed? vmode[i]: 1 byte, 0 word, -1 as --byteaddr says */
static int vol_byte(const int *vmode, int i, int byteaddr)
{
    if (vmode != NULL && vmode[i] >= 0)
        return vmode[i];
    return byteaddr;
}

/* v32mem partition: lay the card out as volumes (count 0: one plain volume),
 * format them, keep a boot image and the settings that are there. size[i] is
 * the volume's words, 0 for an equal share of what the sized ones leave. */
static int cmd_partition(int count, const long *size, const int *vmode, int byteaddr)
{
    static uint32_t sec[BOOT_AREA];
    uint32_t settings[SET_WORDS];
    long bootsz = BOOT_HEADER, each = 0, fixed = 0, autos = 0, at, len, i, areas = 0, vols = 0, nixes = 0;
    int old = is_partitioned();

    if (count < 0 || count > DOS_VOLUMES)
        die("the number of partitions is 0 to %s", "4");
    if (count == 0) {
        part_n = 0;
        return cmd_format(vol_byte(vmode, 0, byteaddr));
    }
    for (i = 0; i < count; i++) {
        if (vmode != NULL && vmode[i] == 2) {       /* @SIZE: a boot image area */
            if (size[i] < PART_BOOT_MIN)
                die_num("a boot image area needs at least %ld words (1K)", PART_BOOT_MIN);
            areas++;
            fixed += size[i];
            continue;
        }
        if (vmode != NULL && vmode[i] == 3)
            nixes++;
        else
            vols++;
        if (size[i] == 0)
            autos++;
        else if (size[i] < PART_MIN)
            die_num("a volume needs at least %ld words (16K)", PART_MIN);
        else
            fixed += size[i];
    }
    if (areas > 1 || vols + nixes < 1)
        die("a layout has one boot image area at most, and at least one volume%s", "");
    if (fixed > CARD_USABLE - PART_FIRST)
        die_num("the sizes do not fit: %ld words are available", (long)(CARD_USABLE - PART_FIRST));
    if (autos) {
        each = (CARD_USABLE - PART_FIRST - fixed) / autos;
        if (each < PART_MIN)
            die_num("the sizes leave too little for the others (%ld words each)", each);
    }
    memset(settings, 0, sizeof settings);
    if (old) {
        bootsz = (long)full[23];
        memcpy(sec, &full[BOOT_START], (size_t)bootsz * 4);
        memcpy(settings, &full[SET_START], sizeof settings);
    }
    sec[0] = BOOT_MAGIC;
    if (!old) {
        sec[1] = BOOT_FIXED;
        for (i = 2; i < BOOT_HEADER; i++)
            sec[i] = 0;
    }
    for (i = 0; i < BOOT_PARTS * BOOT_PART_WORDS; i++)
        sec[BOOT_PART_AT + i] = 0;
    at = PART_FIRST;
    for (i = 0; i < count; i++) {
        len = size[i] ? size[i] : each;
        sec[BOOT_PART_AT + i * BOOT_PART_WORDS] = (vmode != NULL && vmode[i] == 2) ? PART_BOOT :
                                                  (vmode != NULL && vmode[i] == 3) ? PART_NIX : PART_DFS;
        sec[BOOT_PART_AT + i * BOOT_PART_WORDS + 1] = (uint32_t)at;
        sec[BOOT_PART_AT + i * BOOT_PART_WORDS + 2] = (uint32_t)len;
        at += len;
    }
    sec[BOOT_PART_AT + count * BOOT_PART_WORDS] = PART_V32DEV;
    sec[BOOT_PART_AT + count * BOOT_PART_WORDS + 1] = (uint32_t)CARD_USABLE;
    sec[BOOT_PART_AT + count * BOOT_PART_WORDS + 2] = (uint32_t)CARD_V32DEV;
    memset(full, 0, (size_t)CARD_USABLE * 4);   /* the v32dev mailbox stays */
    put_header(full, DFS_VERSION_PART);
    full[22] = BOOT_START;
    full[23] = (uint32_t)bootsz;
    memcpy(&full[SET_START], settings, sizeof settings);
    memcpy(&full[BOOT_START], sec, (size_t)bootsz * 4);
    at = PART_FIRST;
    for (i = 0; i < count; i++) {
        if (!(vmode != NULL && (vmode[i] == 2 || vmode[i] == 3)))
            put_header(&full[at], vol_byte(vmode, i, byteaddr) ? DFS_VERSION_BYTE : DFS_VERSION);
        at += size[i] ? size[i] : each;
    }
    window_active = 0;
    save_image();
    printf("Partitioned %s: %ld volume(s)", img_path, vols);
    at = PART_FIRST;
    for (i = 0; i < count; i++) {
        len = size[i] ? size[i] : each;
        printf("%s %ld%s", i ? "," : ":", len,
               (vmode != NULL && vmode[i] == 2) ? " (boot image area)" :
               (vmode != NULL && vmode[i] == 3) ? " (v32nix volume)" :
               vol_byte(vmode, i, byteaddr) ? " (byte)" : "");
        at += len;
    }
    printf(" words%s%s\n",
           old && sec[3] ? ", boot image kept" : "",
           old && settings[0] == SET_MAGIC ? ", settings kept" : "");
    return 0;
}

/* a partition argument: N (0-4, equal volumes) or SIZE,SIZE... (words, or K);
 * the number of volumes, with the sizes in size[] (0 = an equal share) */
static int parse_partitions(const char *s, long *size, int *vmode)
{
    char *end;
    int n = 0, area, nixv;
    long v;

    v = strtol(s, &end, 10);
    if (end != s && *end == '\0' && v >= 0 && v <= DOS_VOLUMES) {
        for (n = 0; n < DOS_VOLUMES; n++) {
            size[n] = 0;
            vmode[n] = -1;
        }
        return (int)v;
    }
    for (;;) {
        if (n >= DOS_VOLUMES)
            die_num("at most %ld volumes", DOS_VOLUMES);
        while (*s == ' ')
            s++;
        area = 0;
        nixv = 0;
        if (*s == '%') {                  /* %SIZE: a v32nix volume (type 4), not a V32DFS one */
            nixv = 1;
            s++;
        } else if (*s == '@') {                  /* @SIZE: a boot image area, not a volume */
            area = 1;
            s++;
        }
        if (*s == '*' || *s == ',' || *s == '\0') {
            v = 0;
            if (*s == '*')
                s++;
        } else {
            v = strtol(s, &end, 10);
            if (end == s || v < 0)
                die("bad size \"%s\"", s);
            s = end;
            if (*s == 'k' || *s == 'K') {
                v *= 1024;
                s++;
            }
        }
        vmode[n] = -1;                    /* a trailing B or W: this volume's addressing */
        if (area) {
            vmode[n] = 2;
        } else if (nixv) {
            vmode[n] = 3;
        } else if (*s == 'b' || *s == 'B') {
            vmode[n] = 1;
            s++;
        } else if (*s == 'w' || *s == 'W') {
            vmode[n] = 0;
            s++;
        }
        size[n++] = v;
        while (*s == ' ')
            s++;
        if (*s == '\0')
            break;
        if (*s != ',')
            die("bad size list at \"%s\"", s);
        s++;
        if (*s == '\0') {                 /* a trailing comma: one more equal share */
            vmode[n] = -1;
            size[n++] = 0;
            break;
        }
    }
    return n;
}

static uint32_t file_word(FILE *f, int *bad)
{
    unsigned char b[4];

    if (fread(b, 1, 4, f) != 4) {
        *bad = 1;
        return 0;
    }
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
           ((uint32_t)b[3] << 24);
}

/* v32mem sys: install (or with NULL remove) the boot image */
static int cmd_sys(const char *file)
{
    static uint32_t sec[BOOT_AREA];
    uint32_t nimage, ndata, ncode, ndatar, check, sum = 0, kind, mag;
    long payload, i;
    int bad = 0;
    FILE *f;

    if (!is_partitioned())
        die("the card has no boot area: partition it first "
            "(v32mem partition IMAGE N)%s", "");
    memcpy(sec, &full[BOOT_START], (size_t)BOOT_HEADER * 4);
    if (file == NULL) {
        for (i = 2; i < 8; i++)
            sec[i] = 0;
        memcpy(&full[BOOT_START], sec, (size_t)BOOT_HEADER * 4);
        full[23] = BOOT_HEADER;
        {
            long ab, al;

            if (boot_area(&ab, &al))
                memset(&full[ab], 0, BOOT_IMG_HEADER * 4);
        }
        window_active = 0;
        save_image();
        printf("Boot image removed from %s\n", img_path);
        return 0;
    }
    f = fopen(file, "rb");
    if (f == NULL)
        die("cannot open '%s'", file);
    mag = file_word(f, &bad);
    file_word(f, &bad);                     /* file format */
    kind = file_word(f, &bad);
    file_word(f, &bad);                     /* API version */
    nimage = file_word(f, &bad);
    ndata = file_word(f, &bad);
    ncode = file_word(f, &bad);
    ndatar = file_word(f, &bad);
    check = file_word(f, &bad);
    if (bad || mag != MOD_MAGIC)
        die("'%s' is not a module file", file);
    if (kind != MOD_KIND_BOOT)
        die("'%s' is not a boot image (build it with v32mod -b)", file);
    if (nimage < 5 || nimage > (1u << 20) || ncode > (1u << 20) ||
        ndatar > (1u << 20) || ndata < 1)
        die("'%s': bad module header", file);
    payload = 4 + (long)nimage + ncode + ndatar;
    if (BOOT_HEADER + payload > BOOT_AREA) {
        /* too large for the boot sector: it goes into the boot image area (partition type 3) */
        static uint32_t big[1 << 20];
        long ab, al;

        if (payload > (long)(sizeof big / 4) - BOOT_IMG_HEADER)
            die("the boot image is too large (%s)", "over a million words");
        if (!boot_area(&ab, &al))
            die("the boot image is too large for the boot sector (%s): make a boot image area "
                "(v32mem partition IMAGE 64K,@16K)", "4096 words");
        if (al < BOOT_IMG_HEADER + payload)
            die_num("the boot image does not fit the boot image area (%ld words)", al - BOOT_IMG_HEADER);
        big[BOOT_IMG_HEADER] = nimage;
        big[BOOT_IMG_HEADER + 1] = ndata;
        big[BOOT_IMG_HEADER + 2] = ncode;
        big[BOOT_IMG_HEADER + 3] = ndatar;
        for (i = 0; i < (long)(nimage + ncode + ndatar); i++) {
            uint32_t w = file_word(f, &bad);

            big[BOOT_IMG_HEADER + 4 + i] = w;
            sum += w;
        }
        fclose(f);
        if (bad || sum != check)
            die("'%s': damaged module file", file);
        for (sum = 0, i = 0; i < payload; i++)
            sum += big[BOOT_IMG_HEADER + i];
        big[0] = BOOT_MAGIC;
        big[1] = BOOT_RELOC;
        big[2] = 0;
        big[3] = (uint32_t)payload;
        big[4] = 0;
        big[5] = sum;
        big[6] = 0;
        big[7] = 0;
        memcpy(&full[ab], big, (size_t)(BOOT_IMG_HEADER + payload) * 4);
        for (i = 2; i < 8; i++)             /* the boot sector holds no image of its own */
            sec[i] = 0;
        memcpy(&full[BOOT_START], sec, (size_t)BOOT_HEADER * 4);
        full[23] = BOOT_HEADER;
        window_active = 0;
        save_image();
        printf("Boot image installed on %s: %ld words, in the boot image area\n", img_path, payload);
        return 0;
    }
    sec[BOOT_HEADER] = nimage;
    sec[BOOT_HEADER + 1] = ndata;
    sec[BOOT_HEADER + 2] = ncode;
    sec[BOOT_HEADER + 3] = ndatar;
    for (i = 0; i < (long)(nimage + ncode + ndatar); i++) {
        uint32_t w = file_word(f, &bad);

        sec[BOOT_HEADER + 4 + i] = w;
        sum += w;
    }
    fclose(f);
    if (bad || sum != check)
        die("'%s': damaged module file", file);
    for (sum = 0, i = 0; i < payload; i++)
        sum += sec[BOOT_HEADER + i];
    sec[0] = BOOT_MAGIC;
    sec[1] = BOOT_RELOC;
    sec[2] = 0;
    sec[3] = (uint32_t)payload;
    sec[4] = 0;
    sec[5] = sum;
    sec[6] = 0;
    sec[7] = 0;
    memcpy(&full[BOOT_START], sec, (size_t)(BOOT_HEADER + payload) * 4);
    full[23] = (uint32_t)(BOOT_HEADER + payload);
    window_active = 0;
    save_image();
    printf("Boot image installed on %s: %ld words\n", img_path, payload);
    return 0;
}

static int cmd_list(const char *prefixarg)
{
    char path[PATH_CHARS + 1], prefix[PATH_CHARS + 1];
    int i, files = 0, dirs = 0, lp;
    long used = 0;

    if (!disk_ok())
        return 1;
    if (prefixarg != NULL) {
        if (!canon(prefix, prefixarg))
            return 1;
    } else
        prefix[0] = '\0';
    lp = (int)strlen(prefix);

    for (i = 0; i < NENTRIES; i++) {
        get_path(i, path);
        if (path[0] == '\0')
            continue;
        if (lp > 0 && strncmp(path, prefix, (size_t)lp) != 0)
            continue;
        if (lp > 0 && strlen(path) > (size_t)lp && path[lp] != '\\')
            continue;
        if (ent_size(i) < 0) {
            printf("   <DIR>  %s\n", path);
            dirs++;
        } else {
            printf("%7d%c  %s\n", ent_size(i), unit_letter(), path);
            files++;
            used += ent_size(i);
        }
    }
    printf("\n%d file(s), %d dir(s), %ld %ss used, %ld free "
           "of %ld usable %ss (%s-addressed)\n",
           files, dirs, used, bmode ? "byte" : "word",
           total_units() - data_start() - used,
           total_units() - data_start(), bmode ? "byte" : "word",
           bmode ? "byte" : "word");
    return 0;
}

/* repack every file contiguously from data_start(), in directory order, with
 * skip's data dropped and extra (extra_n units) appended last -- the same
 * invariant V32DOS keeps: no overlaps, no gaps */
static void repack(int skip, const uint32_t *extra, long extra_n)
{
    uint32_t *buf;
    long off = 0, total = extra_n, k;
    int i;

    for (i = 0; i < NENTRIES; i++)
        if (!free_entry(i) && i != skip && ent_size(i) > 0)
            total += ent_size(i);
    buf = (uint32_t *)malloc((size_t)(total > 0 ? total : 1) * 4);
    if (buf == NULL)
        die("out of memory", "");

    for (i = 0; i < NENTRIES; i++) {
        int n;

        if (free_entry(i) || i == skip)
            continue;
        n = ent_size(i);
        if (n <= 0) {
            set_ent(i, (int)data_start(), n);
            continue;
        }
        for (k = 0; k < n; k++)
            buf[off + k] = get_unit(ent_start(i) + k);
        set_ent(i, (int)(data_start() + off), n);
        off += n;
    }
    if (extra_n > 0) {
        memcpy(buf + off, extra, (size_t)extra_n * 4);
        off += extra_n;
    }
    /* the data area starts on a word boundary on either kind of card */
    memset(&card[bmode ? BDATA_START : DATA_START], 0,
           (size_t)(span_words - (bmode ? BDATA_START : DATA_START)) * 4);
    for (k = 0; k < off; k++)
        put_unit(data_start() + k, buf[k]);
    free(buf);
}

static int cmd_insert(const char *hostf, const char *dosarg, int binary)
{
    char path[PATH_CHARS + 1];
    unsigned char *data;
    uint32_t *words;
    FILE *f;
    long fsz = 0, j, n, used;
    size_t k, size;
    int i, idx, slot, slash_end;

    if (!disk_ok())
        return 1;

    f = fopen(hostf, "rb");
    if (f == NULL)
        die("cannot open '%s'", hostf);
    if (fseek(f, 0, SEEK_END) != 0 || (fsz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0)
        die("cannot read '%s'", hostf);
    data = (unsigned char *)malloc(fsz > 0 ? (size_t)fsz : 1);
    if (data == NULL)
        die("out of memory", "");
    size = fread(data, 1, (size_t)fsz, f);
    if (size != (size_t)fsz)
        die("cannot read '%s'", hostf);
    fclose(f);

    /* binary: 0 = decide (a file with a NUL byte is a program or a story, not text), 1 = -b raw, 2 = -t text */
    if (binary == 0) {
        for (k = 0; k < size; k++)
            if (data[k] == 0)
                break;
        if (k < size)
            binary = 1;
    }
    if (binary != 1) {                      /* cards carry LF only */
        j = 0;
        for (k = 0; k < size; k++)
            if (data[k] != '\r')
                data[j++] = data[k];
        size = (size_t)j;
    }
    n = (long)size;

    if (!canon(path, dosarg))
        return 1;

    /* a trailing separator, an empty path, or an existing directory means
     * "into that directory": use the host file's base name */
    i = (int)strlen(dosarg);
    slash_end = i > 0 && (dosarg[i - 1] == '\\' || dosarg[i - 1] == '/');
    idx = (path[0] != '\0') ? find_entry(path) : -1;
    if (path[0] == '\0' || slash_end ||
        (idx >= 0 && ent_size(idx) < 0)) {
        if (idx >= 0 && ent_size(idx) < 0) {
            if (!cat_name(path, base_name(hostf))) {
                fprintf(stderr, "v32mem: path too long: '%s'\n", dosarg);
                return 1;
            }
        } else {
            if (!cat_name(path, base_name(hostf))) {
                fprintf(stderr, "v32mem: path too long: '%s'\n", dosarg);
                return 1;
            }
        }
        idx = find_entry(path);
    }

    if (idx >= 0 && ent_size(idx) < 0) {
        fprintf(stderr, "v32mem: '%s' is a directory\n", path);
        return 1;
    }

    /* capacity: a replaced file's words are freed first */
    used = words_used();
    if (idx >= 0 && ent_size(idx) > 0)
        used -= ent_size(idx);
    if (n > total_units() - data_start() - used) {
        fprintf(stderr, "v32mem: '%s' does not fit on the card "
                        "(%ld %ss free)\n",
                hostf, total_units() - data_start() - used,
                bmode ? "byte" : "word");
        return 1;
    }

    if (!make_parents(path))
        return 1;

    /* the entry: reuse the old one, or take a free slot */
    slot = idx;
    if (slot < 0) {
        for (i = 0; i < NENTRIES; i++)
            if (free_entry(i)) {
                slot = i;
                break;
            }
        if (slot < 0) {
            fprintf(stderr, "v32mem: directory full (192 entries)\n");
            return 1;
        }
    }

    /* the new file's units: one byte each, zero extended (a word per byte on
     * a version 1 card; repack() packs them four to a word on version 2) */
    words = (uint32_t *)malloc((size_t)(n > 0 ? n : 1) * 4);
    if (words == NULL)
        die("out of memory", "");
    for (k = 0; k < size; k++)
        words[k] = data[k];
    free(data);

    repack(slot, words, n);                 /* also frees the old data */
    set_path(slot, path);
    used = 0;
    for (i = 0; i < NENTRIES; i++)
        if (!free_entry(i) && i != slot && ent_size(i) > 0)
            used += ent_size(i);
    set_ent(slot, (int)(data_start() + used), (int)n);

    save_image();
    printf("%s -> %s: %ld %ss\n", hostf, path, n, bmode ? "byte" : "word");
    free(words);
    return 0;
}

static int cmd_extract(const char *dos, const char *hostf)
{
    char path[PATH_CHARS + 1];
    FILE *f;
    int i, k;

    if (!disk_ok())
        return 1;
    if (!canon(path, dos))
        return 1;
    i = find_entry(path);
    if (i < 0) {
        fprintf(stderr, "v32mem: no such file: '%s'\n", path);
        return 1;
    }
    if (ent_size(i) < 0) {
        fprintf(stderr, "v32mem: '%s' is a directory\n", path);
        return 1;
    }
    f = fopen(hostf, "wb");
    if (f == NULL)
        die("cannot write '%s'", hostf);
    for (k = 0; k < ent_size(i); k++)
        fputc((int)(get_unit(ent_start(i) + k) & 0xFF), f);
    if (fclose(f) != 0)
        die("write error on '%s'", hostf);
    printf("%s -> %s: %d %ss\n", path, hostf, ent_size(i),
           bmode ? "byte" : "word");
    return 0;
}

static int cmd_delete(const char *dos)
{
    char path[PATH_CHARS + 1], p[PATH_CHARS + 1];
    int i, k, lp;

    if (!disk_ok())
        return 1;
    if (!canon(path, dos))
        return 1;
    i = find_entry(path);
    if (i < 0) {
        fprintf(stderr, "v32mem: no such file: '%s'\n", path);
        return 1;
    }
    if (ent_size(i) < 0) {
        lp = (int)strlen(path);
        for (k = 0; k < NENTRIES; k++) {
            get_path(k, p);
            if (p[0] != '\0' && strncmp(p, path, (size_t)lp) == 0 &&
                p[lp] == '\\') {
                fprintf(stderr, "v32mem: directory '%s' is not empty\n",
                        path);
                return 1;
            }
        }
    }
    set_path(i, "");
    set_ent(i, 0, 0);
    save_image();
    printf("deleted %s\n", path);
    return 0;
}

/* ---- where the cards live ------------------------------------------------ */

#define DEFAULT_CARDS_DIR "/usr/local/Vircon32/Emulator/cards"
#define CARD_EXT          ".memc"

static const char *cards_dir(void)
{
    const char *d = getenv("V32MEM_CARDS");

    return (d != NULL && d[0] != '\0') ? d : DEFAULT_CARDS_DIR;
}

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");

    if (f == NULL)
        return 0;
    fclose(f);
    return 1;
}

static int has_dir_part(const char *s)
{
    return strchr(s, '/') != NULL || strchr(s, '\\') != NULL ||
           (s[0] != '\0' && s[1] == ':');
}

static int ends_with_ci(const char *s, const char *suffix)
{
    size_t ls = strlen(s), lx = strlen(suffix), i;

    if (ls < lx)
        return 0;
    for (i = 0; i < lx; i++)
        if (tolower((unsigned char)s[ls - lx + i]) !=
            tolower((unsigned char)suffix[i]))
            return 0;
    return 1;
}

/* A path given with a directory part is used as is. A bare name is looked
 * for in the cards directory (as given, then with .memc added), then in the
 * current directory; when `create` is set and nothing exists yet, the name
 * is placed in the cards directory (with .memc unless it has an extension). */
static const char *resolve_image(const char *name, int create)
{
    static char path[1100];
    int has_ext = strchr(name, '.') != NULL;

    if (has_dir_part(name))
        return name;
    if (strlen(name) + strlen(cards_dir()) + 8 >= sizeof path)
        die("card name '%s' is too long", name);
    snprintf(path, sizeof path, "%s/%s", cards_dir(), name);
    if (file_exists(path))
        return path;
    if (!has_ext) {
        snprintf(path, sizeof path, "%s/%s%s", cards_dir(), name, CARD_EXT);
        if (file_exists(path))
            return path;
    }
    if (file_exists(name))
        return name;
    if (create) {
        snprintf(path, sizeof path, "%s/%s%s", cards_dir(), name,
                 has_ext ? "" : CARD_EXT);
        return path;
    }
    snprintf(path, sizeof path, "%s/%s", cards_dir(), name);
    return path;
}

/* One line of `v32mem list` with no image: what is in this file? */
static void describe_card(const char *path, char *out, size_t outsz)
{
    FILE *f = fopen(path, "rb");
    long fsz = -1;
    unsigned char hdr[IMG_HDR], raw[(DIR_START + (long)NENTRIES * ENTRY_WORDS) * 4];
    uint32_t w[DIR_START + (long)NENTRIES * ENTRY_WORDS];
    long i, nwords, entries = 0;
    int blank = 1, ours = 1, ended = 0;

    if (f == NULL) {
        snprintf(out, outsz, "cannot open");
        return;
    }
    if (fseek(f, 0, SEEK_END) == 0)
        fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz == IMG_HDR + IMG_BYTES) {
        if (fread(hdr, 1, IMG_HDR, f) != (size_t)IMG_HDR ||
            memcmp(hdr, IMG_MAGIC, IMG_HDR) != 0) {
            fclose(f);
            snprintf(out, outsz, "corrupt V32-MEMC header");
            return;
        }
    } else if (fsz != IMG_BYTES) {
        fclose(f);
        snprintf(out, outsz, "not a memory card image (%ld bytes)", fsz);
        return;
    }
    nwords = (long)(sizeof w / sizeof w[0]);
    if (fread(raw, 1, sizeof raw, f) != sizeof raw) {
        fclose(f);
        snprintf(out, outsz, "truncated");
        return;
    }
    fclose(f);
    for (i = 0; i < nwords; i++)
        w[i] = (uint32_t)raw[i * 4] | ((uint32_t)raw[i * 4 + 1] << 8) |
               ((uint32_t)raw[i * 4 + 2] << 16) | ((uint32_t)raw[i * 4 + 3] << 24);
    for (i = 0; i < SIG_WORDS; i++) {
        uint32_t exp = 0;

        if (!ended) {
            exp = (uint8_t)CARD_SIG[i];
            if (CARD_SIG[i] == '\0')
                ended = 1;
        }
        if (w[i] != 0)
            blank = 0;
        if (w[i] != exp)
            ours = 0;
    }
    if (blank) {
        snprintf(out, outsz, "blank (run: v32mem format, or FDISK in V32DOS)");
    } else if (!ours) {
        char name[SIG_WORDS + 1];

        for (i = 0; i < SIG_WORDS; i++)
            name[i] = (w[i] >= 32 && w[i] < 127) ? (char)w[i] : '\0';
        name[SIG_WORDS] = '\0';
        snprintf(out, outsz, "another program's card (\"%s\")", name);
    } else if (w[SIG_WORDS] == DFS_MAGIC && w[SIG_WORDS + 1] == DFS_VERSION_PART &&
               w[22] == BOOT_START && w[23] >= BOOT_HEADER &&
               w[BOOT_START] == BOOT_MAGIC) {
        int np = 0;

        for (i = 0; i < BOOT_PARTS; i++)
            if (w[BOOT_START + BOOT_PART_AT + i * BOOT_PART_WORDS] == PART_DFS)
                np++;
        snprintf(out, outsz, "V32DOS partitioned card, %d volume(s), boot image: %s",
                 np, w[BOOT_START + 3] ? "yes" : "none");
    } else if (w[SIG_WORDS] != DFS_MAGIC ||
               (w[SIG_WORDS + 1] != DFS_VERSION &&
                w[SIG_WORDS + 1] != DFS_VERSION_BYTE)) {
        snprintf(out, outsz, "V32DOS signature, wrong format: needs v32mem format / FDISK");
    } else {
        int stride = (w[SIG_WORDS + 1] == DFS_VERSION_BYTE) ? BENTRY_WORDS : ENTRY_WORDS;

        for (i = 0; i < NENTRIES; i++)
            if ((w[DIR_START + i * stride] & 0xFF) != 0)
                entries++;
        snprintf(out, outsz, "V32DOS disk (%s-addressed), %ld %s",
                 stride == BENTRY_WORDS ? "byte" : "word", entries,
                 entries == 1 ? "entry" : "entries");
    }
}

static int name_cmp(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* `v32mem list` with no image: the cards directory, one card per line. */
static int cmd_list_cards(void)
{
    DIR *d = opendir(cards_dir());
    struct dirent *e;
    char **names = NULL;
    int n = 0, i, width = 0;

    if (d == NULL) {
        fprintf(stderr, "v32mem: cannot read the cards directory '%s'\n"
                        "        (set V32MEM_CARDS to where your *.memc files are)\n",
                cards_dir());
        return 1;
    }
    while ((e = readdir(d)) != NULL) {
        if (!ends_with_ci(e->d_name, CARD_EXT) && !ends_with_ci(e->d_name, ".mem"))
            continue;
        names = (char **)realloc(names, sizeof(char *) * (size_t)(n + 1));
        if (names == NULL)
            die("out of memory", "");
        names[n] = strdup(e->d_name);
        if ((int)strlen(names[n]) > width)
            width = (int)strlen(names[n]);
        n++;
    }
    closedir(d);
    qsort(names, (size_t)n, sizeof(char *), name_cmp);
    printf("Memory cards in %s:\n", cards_dir());
    if (n == 0)
        printf("  (none: no *%s files)\n", CARD_EXT);
    for (i = 0; i < n; i++) {
        char full[1100], what[160];

        snprintf(full, sizeof full, "%s/%s", cards_dir(), names[i]);
        describe_card(full, what, sizeof what);
        printf("  %-*s  %s\n", width, names[i], what);
        free(names[i]);
    }
    free(names);
    return 0;
}

/* ---- main ---------------------------------------------------------------- */

static void usage(void)
{
    fprintf(stderr,
        "usage: v32mem list                       (the cards directory)\n"
        "       v32mem list    IMAGE [path]\n"
        "       v32mem insert  IMAGE HOSTFILE DOSPATH [-b]\n"
        "       v32mem extract IMAGE DOSPATH HOSTFILE\n"
        "       v32mem delete  IMAGE DOSPATH\n"
        "       v32mem format  IMAGE [--byteaddr] [-p N]\n"
        "       v32mem parts   IMAGE                (partitions and boot image)\n"
        "       v32mem partition IMAGE N|SIZES [--byteaddr]  (N = 0..4 equal volumes, or\n"
        "                                          SIZES like 64K,*B,32K: words, K = 1024, * = the rest,\n"
        "                                          a trailing B or W makes that volume byte- or word-addressed;\n"
        "                                          @SIZE is a boot image area, %%SIZE a v32nix volume (type 4))\n"
        "       v32mem sys     IMAGE BOOTFILE | -r  (install / remove a boot image)\n"
        "\n"
        "  IMAGE: a card name (looked up in the cards directory, which is\n"
        "         %s,\n"
        "         or $V32MEM_CARDS) or a path to a card file.\n"
        "  -b  insert raw bytes; -t always strip CR; default: strip CR (cards carry LF only)\n"
        "      unless the file holds a NUL byte (a program, a story file), which is then raw\n"
        "  -p N  work on partition N (1-4) of a partitioned card (default 1)\n"
        "  --byteaddr  format as a byte-addressed card (V32DOS's BYTEADDR.SYS):\n"
        "         four bytes to a word, four times the room. list/insert/\n"
        "         extract/delete recognize either kind by themselves.\n",
        cards_dir());
    exit(2);
}

int main(int argc, char **argv)
{
    char *cmd;
    int i, j, binary = 0, byteaddr = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--byteaddr") == 0) {
            byteaddr = 1;
            for (j = i; j + 1 < argc; j++)
                argv[j] = argv[j + 1];
            argc--;
            i--;
        } else if (strcmp(argv[i], "-b") == 0 || strcmp(argv[i], "-t") == 0) {
            binary = argv[i][1] == 'b' ? 1 : 2;
            for (j = i; j + 1 < argc; j++)
                argv[j] = argv[j + 1];
            argc--;
            i--;
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            part_n = atoi(argv[i + 1]);
            if (part_n < 1 || part_n > BOOT_PARTS)
                usage();
            for (j = i; j + 2 < argc; j++)
                argv[j] = argv[j + 2];
            argc -= 2;
            i--;
        }
    }
    if (argc == 2 && strcmp(argv[1], "list") == 0)
        return cmd_list_cards();
    if (argc < 3)
        usage();
    cmd = argv[1];
    img_path = resolve_image(argv[2], strcmp(cmd, "format") == 0 ||
                                      strcmp(cmd, "partition") == 0);

    if (strcmp(cmd, "format") == 0 || strcmp(cmd, "partition") == 0) {
        FILE *f;
        long fsz = -1;

        if (strcmp(cmd, "partition") == 0 ? argc != 4 : argc != 3)
            usage();
        /* keep a raw image raw; anything else gets the standard header */
        f = fopen(img_path, "rb");
        if (f != NULL) {
            if (fseek(f, 0, SEEK_END) == 0)
                fsz = ftell(f);
            fclose(f);
        }
        had_header = (fsz != IMG_BYTES);
        if (fsz >= 0)
            load_image(img_path);          /* what is on it (a boot image, the BIOS's block) */
        if (strcmp(cmd, "partition") == 0)
        {
            long psize[DOS_VOLUMES];
            int pmode[DOS_VOLUMES];
            int pn = parse_partitions(argv[3], psize, pmode);

            return cmd_partition(pn, psize, pmode, byteaddr);
        }
        if (part_n) {
            if (fsz < 0)
                die("no such card%s", "");
            select_window();
        }
        return cmd_format(byteaddr);
    }

    if (byteaddr)
        usage();                            /* only `format` takes it */
    load_image(img_path);

    if (strcmp(cmd, "parts") == 0) {
        if (argc != 3)
            usage();
        return cmd_parts();
    }
    if (strcmp(cmd, "sys") == 0) {
        if (argc != 4)
            usage();
        return cmd_sys(strcmp(argv[3], "-r") == 0 ? NULL : argv[3]);
    }
    select_window();
    if (strcmp(cmd, "list") == 0) {
        if (argc != 3 && argc != 4)
            usage();
        return cmd_list(argc == 4 ? argv[3] : NULL);
    }
    if (strcmp(cmd, "insert") == 0) {
        if (argc != 5)
            usage();
        return cmd_insert(argv[3], argv[4], binary);
    }
    if (strcmp(cmd, "extract") == 0) {
        if (argc != 5)
            usage();
        return cmd_extract(argv[3], argv[4]);
    }
    if (strcmp(cmd, "delete") == 0) {
        if (argc != 4)
            usage();
        return cmd_delete(argv[3]);
    }
    usage();
    return 2;
}
