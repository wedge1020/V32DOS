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
 *  insert also strips CR characters: cards carry LF only).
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
 *  The flag -b (anywhere) inserts raw bytes: no CR stripping.
 *
 *  IMAGE may be a plain card name: it is looked up in the emulator's cards
 *  directory, /usr/local/Vircon32/Emulator/cards (override it with the
 *  environment variable V32MEM_CARDS), trying NAME and NAME.memc there, then
 *  NAME in the current directory. An IMAGE with a path in it (./card.memc,
 *  ~/cards/x.memc, C:\x.memc) is used exactly as given. `format` of a name
 *  that does not exist yet creates NAME.memc in the cards directory.
 *
 *  The card is edited offline: close the image in the emulator first.
 * ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <dirent.h>

/* ---- the V32DOS on-card format, mirroring src/v32dos.c and src/fs.c ---- */

#define CARD_WORDS   262144L                 /* DOS_CARD_WORDS */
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

/* ---- the host image file ---- */

#define IMG_MAGIC  "V32-MEMC"
#define IMG_HDR    8L
#define IMG_BYTES  (CARD_WORDS * 4L)         /* 1048576 */

static uint32_t card[CARD_WORDS];
static const char *img_path;
static int had_header;                      /* image had the 8-byte header */
static int bmode;                           /* the card is version 2 (bytes) */

/* the units start, size and the data area are counted in: words on a
 * version 1 card, bytes on a version 2 one */
static long data_start(void) { return bmode ? BDATA_START * 4 : DATA_START; }
static long total_units(void) { return bmode ? CARD_WORDS * 4 : CARD_WORDS; }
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
    long fsz;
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
        card[i] = (uint32_t)body[i * 4] |
                  ((uint32_t)body[i * 4 + 1] << 8) |
                  ((uint32_t)body[i * 4 + 2] << 16) |
                  ((uint32_t)body[i * 4 + 3] << 24);
    free(body);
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

    body = (unsigned char *)malloc(IMG_BYTES);
    if (body == NULL)
        die("out of memory", "");
    for (i = 0; i < CARD_WORDS; i++) {
        uint32_t w = card[i];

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

static int cmd_format(int byteaddr)
{
    int i, ended;

    bmode = byteaddr;
    for (i = 0; i < CARD_WORDS; i++)
        card[i] = 0;
    ended = 0;
    for (i = 0; i < SIG_WORDS; i++) {
        card[i] = 0;
        if (!ended) {
            if (CARD_SIG[i] != '\0')
                card[i] = (uint8_t)CARD_SIG[i];
            else
                ended = 1;
        }
    }
    card[SIG_WORDS] = DFS_MAGIC;
    card[SIG_WORDS + 1] = byteaddr ? DFS_VERSION_BYTE : DFS_VERSION;
    /* words 22, 23 stay reserved (zero); the directory is empty */
    save_image();
    printf("Formatted %s as a V32DOS disk (%s-addressed): %ld free %ss\n",
           img_path, byteaddr ? "byte" : "word",
           total_units() - data_start(), byteaddr ? "byte" : "word");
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
           (size_t)(CARD_WORDS - (bmode ? BDATA_START : DATA_START)) * 4);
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
    long fsz, j, n, used;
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

    if (!binary) {                          /* cards carry LF only */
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
        "       v32mem format  IMAGE [--byteaddr]\n"
        "\n"
        "  IMAGE: a card name (looked up in the cards directory, which is\n"
        "         %s,\n"
        "         or $V32MEM_CARDS) or a path to a card file.\n"
        "  -b  insert raw bytes (default strips CR: cards carry LF only)\n"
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
        } else if (strcmp(argv[i], "-b") == 0) {
            binary = 1;
            for (j = i; j + 1 < argc; j++)
                argv[j] = argv[j + 1];
            argc--;
            i--;
        }
    }
    if (argc == 2 && strcmp(argv[1], "list") == 0)
        return cmd_list_cards();
    if (argc < 3)
        usage();
    cmd = argv[1];
    img_path = resolve_image(argv[2], strcmp(cmd, "format") == 0);

    if (strcmp(cmd, "format") == 0) {
        FILE *f;
        long fsz = -1;

        if (argc != 3)
            usage();
        /* keep a raw image raw; anything else gets the standard header */
        f = fopen(img_path, "rb");
        if (f != NULL) {
            if (fseek(f, 0, SEEK_END) == 0)
                fsz = ftell(f);
            fclose(f);
        }
        had_header = (fsz != IMG_BYTES);
        return cmd_format(byteaddr);
    }

    if (byteaddr)
        usage();                            /* only `format` takes it */
    load_image(img_path);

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
