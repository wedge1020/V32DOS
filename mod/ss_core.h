/* ****************************************************************************
 *  ss_core.h -- the heart of SPACESAVE.SYS: a compressed volume.
 *
 *  Included as one source text by mod/spacesave.c (the driver, which runs on
 *  the console) and by examples/sstest.c (a PC test that hammers the same
 *  code on a plain array). It is plain C of the subset v32c takes, and talks to
 *  the card only through four functions the includer defines:
 *
 *      void ss_pread (struct ss_vol *v, int *dst, int off, int n);
 *      void ss_pwrite(struct ss_vol *v, int *src, int off, int n);
 *      int *ss_alloc(int words);          void ss_release(int *p);
 *
 *  (off counts words from the first word of the VOLUME, not of the card.)
 *
 *  The volume, in words (V32DFS header version 5, "space"):
 *
 *     0..19    the game signature, as in every V32DFS volume
 *     20, 21   magic "V3DF" and format version 5
 *     22, 23   0
 *     24       SS_MAGIC ("SPSV")        25  layout version, 1
 *     26       block size B in words    27  cluster size C in words
 *     28       number of blocks         29  number of clusters
 *     30       map position (SS_HDR)    31  position of cluster 0
 *     32..     the BLOCK MAP: one word per block
 *     then     the clusters: the compressed blocks
 *
 *  The volume holds a LOGICAL space of nblk * B words, which the layer above
 *  (a normal V32DFS volume, word- or byte-addressed) reads and writes as if it
 *  were a card of that size. Every block of B (256) words is stored on its
 *  own, compressed, in a run of clusters of C (8) words. A block that was
 *  never written, or is all zero, takes no clusters at all. A map word:
 *
 *     bits 0..19   first cluster of the run
 *     bits 20..25  clusters in the run (0: the block is all zero)
 *     bits 26..27  how it is stored: 0 raw words, 1 LZ over one byte per word
 *                  (every word was 0..255: text), 2 LZ over four bytes per word
 *
 *  LZ is a plain LZSS: groups of a flag byte and 8 items, bit 0 a literal
 *  byte and bit 1 a match of two bytes (length 3..66, distance 1..1023).
 * ****************************************************************************/

#define SS_MAGIC    0x56535053
#define SS_LAYOUT   1
#define SS_B        256
#define SS_C        8
#define SS_HDR      32
#define SS_HDRSTART 24

struct ss_vol {
    int dev;                /* the device (for the includer's use) */
    int span;               /* the volume's words on the card */
    int nblk;               /* blocks, so nblk * SS_B logical words */
    int ncl;                /* clusters */
    int map_at;             /* word position of the map */
    int data_at;            /* word position of cluster 0 */
    int ratio;              /* the ratio it was made for */
    int *map;               /* the map, in memory */
    int *bits;              /* one bit a cluster: 1 used */
    int free_cl;            /* clusters not used (ncl - used_cl) */
    int used_cl;            /* clusters used */
    int nz;                 /* blocks that take clusters */
    int hint;               /* where the last run was found */
    int failed;             /* a write could not be done: the card is full */
    int attached;
};

/* the last block decoded, so that a byte-driver reading the same block ten
 * times decodes it once */
static struct ss_vol *ss_cvol;
static int ss_cblk = -1;
static int ss_cache[SS_B];

static int ss_bytes[4 * SS_B + 4];   /* a block, one byte a word */
static int ss_cbuf[4 * SS_B + 4 * SS_B / 8 + 16];  /* compressed bytes */
static int ss_head[512];
static int ss_prev[4 * SS_B + 4];
static int ss_wbuf[SS_B + SS_C];     /* a block as stored: words */
static int ss_mbuf[SS_B + SS_C];     /* for moving blocks about */
static int ss_blk[SS_B];

/* ---- LZ ------------------------------------------------------------------------ */

static void ss_hash_in(int p, int n)
{
    int h;

    if (p + 2 >= n)
        return;
    h = ((ss_bytes[p] << 4) ^ (ss_bytes[p + 1] << 2) ^ ss_bytes[p + 2]) & 511;
    ss_prev[p] = ss_head[h];
    ss_head[h] = p;
}

/* ss_bytes[0..n) -> ss_cbuf; the number of bytes made */
static int ss_lz(int n)
{
    int i = 0, o = 1, fp = 0, flags = 0, nb = 0;
    int h, j, k, len, best, bd, steps, limit;

    for (k = 0; k < 512; k++)
        ss_head[k] = -1;
    while (i < n) {
        best = 0;
        bd = 0;
        if (i + 2 < n) {
            h = ((ss_bytes[i] << 4) ^ (ss_bytes[i + 1] << 2) ^ ss_bytes[i + 2]) & 511;
            j = ss_head[h];
            steps = 0;
            limit = n - i;
            if (limit > 66)
                limit = 66;
            while (j >= 0 && steps < 16 && i - j <= 1023) {
                len = 0;
                while (len < limit && ss_bytes[j + len] == ss_bytes[i + len])
                    len++;
                if (len > best) {
                    best = len;
                    bd = i - j;
                }
                j = ss_prev[j];
                steps++;
            }
        }
        if (best >= 3) {
            flags |= 1 << nb;
            ss_cbuf[o] = (best - 3) | ((bd & 3) << 6);
            ss_cbuf[o + 1] = bd >> 2;
            o += 2;
            for (k = 0; k < best; k++)
                ss_hash_in(i + k, n);
            i += best;
        } else {
            ss_cbuf[o] = ss_bytes[i];
            o++;
            ss_hash_in(i, n);
            i++;
        }
        nb++;
        if (nb == 8) {
            ss_cbuf[fp] = flags;
            fp = o;
            o++;
            flags = 0;
            nb = 0;
        }
    }
    if (nb > 0)
        ss_cbuf[fp] = flags;
    else
        o--;                        /* the flag byte reserved but not used */
    return o;
}

/* ss_cbuf (len bytes) -> ss_bytes[0..n); 1 if it was sound */
static int ss_unlz(int n, int len)
{
    int i = 0, o = 0, flags, b, b0, b1, d, l, k;

    while (o < n) {
        if (i >= len)
            return 0;
        flags = ss_cbuf[i];
        i++;
        for (b = 0; b < 8 && o < n; b++) {
            if ((flags >> b) & 1) {
                if (i + 1 >= len)
                    return 0;
                b0 = ss_cbuf[i];
                b1 = ss_cbuf[i + 1];
                i += 2;
                l = (b0 & 63) + 3;
                d = ((b0 >> 6) & 3) | (b1 << 2);
                if (d < 1 || d > o)
                    return 0;
                for (k = 0; k < l && o < n; k++) {
                    ss_bytes[o] = ss_bytes[o - d];
                    o++;
                }
            } else {
                if (i >= len)
                    return 0;
                ss_bytes[o] = ss_cbuf[i];
                o++;
                i++;
            }
        }
    }
    return 1;
}

/* ---- one block <-> its stored form ------------------------------------------------ */

/* in[SS_B] -> ss_wbuf: the words to store, and *mode. Returns their number,
 * 0 when the block is all zero. */
static int ss_encode(int *in, int *mode)
{
    int i, k, n, len, m, zero = 1, small = 1;

    for (i = 0; i < SS_B; i++) {
        if (in[i] != 0)
            zero = 0;
        if (in[i] < 0 || in[i] > 255)
            small = 0;
    }
    if (zero) {
        *mode = 0;
        return 0;
    }
    if (small) {
        n = SS_B;
        for (i = 0; i < SS_B; i++)
            ss_bytes[i] = in[i];
    } else {
        n = 4 * SS_B;
        for (i = 0; i < SS_B; i++) {
            ss_bytes[i * 4] = in[i] & 255;
            ss_bytes[i * 4 + 1] = (in[i] >> 8) & 255;
            ss_bytes[i * 4 + 2] = (in[i] >> 16) & 255;
            ss_bytes[i * 4 + 3] = (in[i] >> 24) & 255;
        }
    }
    len = ss_lz(n);
    m = (len + 3) >> 2;
    if (m < SS_B) {
        for (k = 0; k < m; k++)
            ss_wbuf[k] = 0;
        for (k = 0; k < len; k++)
            ss_wbuf[k >> 2] |= ss_cbuf[k] << ((k & 3) << 3);
        *mode = small ? 1 : 2;
        return m;
    }
    for (i = 0; i < SS_B; i++)
        ss_wbuf[i] = in[i];
    *mode = 0;
    return SS_B;
}

/* ss_wbuf (m words stored in the given mode) -> out[SS_B]; 1 if sound */
static int ss_decode(int mode, int m, int *out)
{
    int i, n;

    if (mode == 0) {
        for (i = 0; i < SS_B; i++)
            out[i] = i < m ? ss_wbuf[i] : 0;
        return 1;
    }
    for (i = 0; i < m * 4; i++)
        ss_cbuf[i] = (ss_wbuf[i >> 2] >> ((i & 3) << 3)) & 255;
    n = mode == 1 ? SS_B : 4 * SS_B;
    if (!ss_unlz(n, m * 4))
        return 0;
    if (mode == 1) {
        for (i = 0; i < SS_B; i++)
            out[i] = ss_bytes[i];
    } else {
        for (i = 0; i < SS_B; i++)
            out[i] = ss_bytes[i * 4] | (ss_bytes[i * 4 + 1] << 8) |
                     (ss_bytes[i * 4 + 2] << 16) | (ss_bytes[i * 4 + 3] << 24);
    }
    return 1;
}

/* ---- clusters -------------------------------------------------------------------------- */

static int ss_used(struct ss_vol *v, int c)
{
    return (v->bits[c >> 5] >> (c & 31)) & 1;
}

static void ss_mark(struct ss_vol *v, int c, int n, int used)
{
    int i;

    for (i = c; i < c + n; i++) {
        if (used)
            v->bits[i >> 5] |= 1 << (i & 31);
        else
            v->bits[i >> 5] &= ~(1 << (i & 31));
    }
}

/* a run of n free clusters, first fit from the hint on, then from the start;
 * its first cluster, or -1 */
static int ss_find(struct ss_vol *v, int n)
{
    int pass, c, end, run, start;

    for (pass = 0; pass < 2; pass++) {
        c = pass == 0 ? v->hint : 0;
        end = pass == 0 ? v->ncl : v->hint + n;
        if (end > v->ncl)
            end = v->ncl;
        run = 0;
        start = c;
        while (c < end) {
            if ((c & 31) == 0 && v->bits[c >> 5] == -1) {   /* a full word */
                c += 32;
                run = 0;
                start = c;
                continue;
            }
            if (ss_used(v, c)) {
                run = 0;
                start = c + 1;
            } else {
                run++;
                if (run == n)
                    return start;
            }
            c++;
        }
    }
    return -1;
}

/* put a map word in place (memory and card) and keep the counts */
static void ss_set_entry(struct ss_vol *v, int b, int e)
{
    int old = v->map[b];

    v->used_cl += ((e >> 20) & 63) - ((old >> 20) & 63);
    v->nz += (((e >> 20) & 63) != 0) - (((old >> 20) & 63) != 0);
    v->free_cl = v->ncl - v->used_cl;
    v->map[b] = e;
    ss_pwrite(v, &v->map[b], v->map_at + b, 1);
}

static void ss_rebuild(struct ss_vol *v)
{
    int i, c, e, n;

    for (i = 0; i < (v->ncl + 31) / 32; i++)
        v->bits[i] = 0;
    v->used_cl = 0;
    v->nz = 0;
    for (i = 0; i < v->nblk; i++) {
        e = v->map[i];
        n = (e >> 20) & 63;
        c = e & 0xFFFFF;
        if (n == 0)
            continue;
        if (c + n > v->ncl) {
            v->map[i] = 0;                  /* damaged: forgotten */
            continue;
        }
        ss_mark(v, c, n, 1);
        v->used_cl += n;
        v->nz++;
    }
    v->free_cl = v->ncl - v->used_cl;
}

/* Pack the stored blocks to the start of the cluster area, so that the free
 * clusters are one run. 1 if done. */
static int ss_compact(struct ss_vol *v)
{
    int *order;
    int i, j, k, t, n, e, cursor, cnt, from, gap;

    order = ss_alloc(v->nz > 0 ? v->nz : 1);
    if (order == 0)
        return 0;
    n = 0;
    for (i = 0; i < v->nblk; i++)
        if (((v->map[i] >> 20) & 63) != 0) {
            order[n] = i;
            n++;
        }
    for (gap = n / 2; gap > 0; gap /= 2)            /* shell sort by first cluster */
        for (i = gap; i < n; i++) {
            t = order[i];
            for (j = i; j >= gap &&
                        (v->map[order[j - gap]] & 0xFFFFF) > (v->map[t] & 0xFFFFF);
                 j -= gap)
                order[j] = order[j - gap];
            order[j] = t;
        }
    cursor = 0;
    for (k = 0; k < n; k++) {
        e = v->map[order[k]];
        cnt = (e >> 20) & 63;
        from = e & 0xFFFFF;
        if (from != cursor) {
            ss_pread(v, ss_mbuf, v->data_at + from * SS_C, cnt * SS_C);
            ss_pwrite(v, ss_mbuf, v->data_at + cursor * SS_C, cnt * SS_C);
            e = (e & ~0xFFFFF) | cursor;
            v->map[order[k]] = e;
            ss_pwrite(v, &v->map[order[k]], v->map_at + order[k], 1);
        }
        cursor += cnt;
    }
    ss_release(order);
    for (i = 0; i < (v->ncl + 31) / 32; i++)
        v->bits[i] = 0;
    ss_mark(v, 0, cursor, 1);
    v->hint = cursor;
    return 1;
}

/* ---- blocks ------------------------------------------------------------------------------ */

/* block b -> out[SS_B]; 1 if sound */
static int ss_read_block(struct ss_vol *v, int b, int *out)
{
    int e, cnt, mode, i;

    if (ss_cvol == v && ss_cblk == b) {
        for (i = 0; i < SS_B; i++)
            out[i] = ss_cache[i];
        return 1;
    }
    e = v->map[b];
    cnt = (e >> 20) & 63;
    mode = (e >> 26) & 3;
    if (cnt == 0) {
        for (i = 0; i < SS_B; i++)
            out[i] = 0;
        return 1;
    }
    if ((e & 0xFFFFF) + cnt > v->ncl)
        return 0;
    ss_pread(v, ss_wbuf, v->data_at + (e & 0xFFFFF) * SS_C, cnt * SS_C);
    if (!ss_decode(mode, cnt * SS_C, out))
        return 0;
    ss_cvol = v;
    ss_cblk = b;
    for (i = 0; i < SS_B; i++)
        ss_cache[i] = out[i];
    return 1;
}

/* in[SS_B] -> block b. 1 if done, else 0 and v->failed (no room) */
static int ss_write_block(struct ss_vol *v, int b, int *in)
{
    int old = v->map[b];
    int oldn = (old >> 20) & 63;
    int m, mode, cn, at, i;

    if (ss_cvol == v && ss_cblk == b)
        ss_cblk = -1;
    m = ss_encode(in, &mode);
    if (m == 0) {
        if (oldn != 0)
            ss_mark(v, old & 0xFFFFF, oldn, 0);
        ss_set_entry(v, b, 0);
        return 1;
    }
    cn = (m + SS_C - 1) / SS_C;
    for (i = m; i < cn * SS_C; i++)
        ss_wbuf[i] = 0;
    if (oldn != 0)
        ss_mark(v, old & 0xFFFFF, oldn, 0);         /* its room is ours to reuse */
    at = ss_find(v, cn);
    if (at < 0 && v->free_cl + oldn >= cn) {
        if (oldn != 0)
            ss_set_entry(v, b, 0);                  /* the old copy goes: only the new one counts */
        if (ss_compact(v))
            at = ss_find(v, cn);
        oldn = 0;
    }
    if (at < 0) {
        if (oldn != 0)
            ss_mark(v, old & 0xFFFFF, oldn, 1);     /* it stays as it was */
        v->failed = 1;
        return 0;
    }
    ss_pwrite(v, ss_wbuf, v->data_at + at * SS_C, cn * SS_C);
    ss_mark(v, at, cn, 1);
    v->hint = at + cn;
    if (v->hint >= v->ncl)
        v->hint = 0;
    ss_set_entry(v, b, at | (cn << 20) | (mode << 26));
    return 1;
}

/* ---- the logical space -------------------------------------------------------------------- */

static int ss_lwords(struct ss_vol *v)
{
    return v->nblk * SS_B;
}

/* n words from logical word off. Words past the end read as 0. */
static void ss_read(struct ss_vol *v, int *dst, int off, int n)
{
    int b, o, take, i;

    while (n > 0) {
        b = off / SS_B;
        o = off % SS_B;
        take = SS_B - o;
        if (take > n)
            take = n;
        if (off < 0 || b >= v->nblk) {
            for (i = 0; i < n; i++)
                dst[i] = 0;
            return;
        }
        if (!ss_read_block(v, b, ss_blk))
            for (i = 0; i < SS_B; i++)
                ss_blk[i] = 0;                      /* a damaged block reads as zeros */
        for (i = 0; i < take; i++)
            dst[i] = ss_blk[o + i];
        dst += take;
        off += take;
        n -= take;
    }
}

/* n words to logical word off. 0 if the card ran out of room (v->failed). */
static int ss_write(struct ss_vol *v, int *src, int off, int n)
{
    int b, o, take, i;

    while (n > 0) {
        b = off / SS_B;
        o = off % SS_B;
        take = SS_B - o;
        if (take > n)
            take = n;
        if (off < 0 || b >= v->nblk)
            return 0;
        if (take < SS_B) {
            if (!ss_read_block(v, b, ss_blk))
                for (i = 0; i < SS_B; i++)
                    ss_blk[i] = 0;
            for (i = 0; i < take; i++)
                ss_blk[o + i] = src[i];
        } else {
            for (i = 0; i < SS_B; i++)
                ss_blk[i] = src[i];
        }
        if (!ss_write_block(v, b, ss_blk))
            return 0;
        src += take;
        off += take;
        n -= take;
    }
    return 1;
}

/* How many more logical words can probably be stored: the free clusters, at
 * the ratio the blocks stored so far are getting (the made-for ratio when
 * there are none yet, and never worse than one to one). */
static int ss_free_estimate(struct ss_vol *v)
{
    int r16;

    if (v->used_cl > 0)
        r16 = v->nz * SS_B * 16 / (v->used_cl * SS_C);
    else
        r16 = v->ratio * 16;
    if (r16 < 16)
        r16 = 16;
    return v->free_cl * SS_C * r16 / 16;
}

/* ---- making and opening a volume ------------------------------------------------------------ */

/* geometry for a volume of `span` words made for the given ratio: 1 if it works */
static int ss_geometry(struct ss_vol *v, int span, int ratio)
{
    v->span = span;
    v->ratio = ratio;
    v->nblk = ratio * (span - SS_HDR) / (SS_B + ratio);
    v->map_at = SS_HDR;
    v->data_at = SS_HDR + v->nblk;
    v->ncl = (span - v->data_at) / SS_C;
    return v->nblk >= 8 && v->ncl >= 16 && v->ncl < 0xFFFFF;
}

/* write words 24..31 and an empty map. The caller has written 0..23. */
static int ss_make(struct ss_vol *v, int span, int ratio)
{
    int hdr[8];
    int zero[64];
    int i, at, n;

    if (!ss_geometry(v, span, ratio))
        return 0;
    hdr[0] = SS_MAGIC;
    hdr[1] = SS_LAYOUT;
    hdr[2] = SS_B;
    hdr[3] = SS_C;
    hdr[4] = v->nblk;
    hdr[5] = v->ncl;
    hdr[6] = v->map_at;
    hdr[7] = v->data_at;
    ss_pwrite(v, hdr, SS_HDRSTART, 8);
    for (i = 0; i < 64; i++)
        zero[i] = 0;
    for (at = 0; at < v->nblk; at += 64) {
        n = v->nblk - at;
        if (n > 64)
            n = 64;
        ss_pwrite(v, zero, v->map_at + at, n);
    }
    return 1;
}

/* open a volume made before: read the header and the map. 1 if it is sound. */
static int ss_open(struct ss_vol *v, int span)
{
    int hdr[8];
    int at, n;

    v->attached = 0;
    ss_pread(v, hdr, SS_HDRSTART, 8);
    if (hdr[0] != SS_MAGIC || hdr[1] != SS_LAYOUT || hdr[2] != SS_B ||
        hdr[3] != SS_C)
        return 0;
    v->span = span;
    v->nblk = hdr[4];
    v->ncl = hdr[5];
    v->map_at = hdr[6];
    v->data_at = hdr[7];
    if (v->nblk < 1 || v->ncl < 1 || v->map_at != SS_HDR ||
        v->data_at != v->map_at + v->nblk ||
        v->data_at + v->ncl * SS_C > span || v->ncl >= 0xFFFFF)
        return 0;
    v->ratio = (v->nblk * SS_B + (v->ncl * SS_C) / 2) / (v->ncl * SS_C);
    v->map = ss_alloc(v->nblk);
    v->bits = ss_alloc((v->ncl + 31) / 32);
    if (v->map == 0 || v->bits == 0) {
        if (v->map != 0)
            ss_release(v->map);
        if (v->bits != 0)
            ss_release(v->bits);
        v->map = 0;
        v->bits = 0;
        return 0;
    }
    for (at = 0; at < v->nblk; at += 256) {
        n = v->nblk - at;
        if (n > 256)
            n = 256;
        ss_pread(v, &v->map[at], v->map_at + at, n);
    }
    ss_rebuild(v);
    v->hint = 0;
    v->failed = 0;
    v->attached = 1;
    if (ss_cvol == v)
        ss_cblk = -1;
    return 1;
}

static void ss_close(struct ss_vol *v)
{
    if (v->attached) {
        ss_release(v->map);
        ss_release(v->bits);
    }
    v->map = 0;
    v->bits = 0;
    v->attached = 0;
    if (ss_cvol == v)
        ss_cblk = -1;
}
