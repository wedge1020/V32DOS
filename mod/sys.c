/* ****************************************************************************
 *  sys.c -- the SYS command: install a boot image on the memory card or on a
 *  host disk.
 *
 *    SYS [target] file   copy the boot image `file` (built with v32mod -b) to
 *                        where the BIOS looks for it
 *    SYS [target]        show what is installed
 *    SYS [target] /R     remove the boot image (the volumes stay as they are)
 *
 *  target is MEM: (the card, the default) or DISK: .. DISK8: (any volume of a
 *  host disk: the disk's boot area, not the volume, is written).
 *
 *  Needs a partitioned card or disk (FDISK, P or D), whose header points at
 *  the boot sector (docs/BOOT.md). An image that fits the boot sector goes
 *  into its payload; a larger one goes into a **boot image area** (partition
 *  type 3, which FDISK makes when asked) and the boot sector then holds no
 *  image of its own. The partition table stays. A program module: nothing here
 *  but the API table (mod/dosmod.h).
 * ****************************************************************************/

#include "dosmod.h"

static int target = -1;                /* -1: the memory card, else the host disk's device */
static int limit = CARD_USABLE;        /* words of the medium we may use */

static void rd(int *buf, int off, int n)
{
    if (target < 0)
        os->card_read((char *)buf, off, n);
    else if (!os->disk_read(target, buf, off, n))
        os->print_error();
}

static int wr(int *buf, int off, int n)
{
    if (target < 0) {
        os->card_write((char *)buf, off, n);
        return 1;
    }
    if (!os->disk_write(target, buf, off, n)) {
        os->print_error();
        return 0;
    }
    return 1;
}

static void name_target(void)
{
    os->puts(target < 0 ? "MEM:" : dfs_devname(target));
}

static int word(int h, int *bad)       /* the next 32-bit word of a file */
{
    int i, c, w = 0;

    for (i = 0; i < 4; i++) {
        c = os->fgetc(h);
        if (c < 0) {
            *bad = 1;
            return 0;
        }
        w |= (c & 255) << (i * 8);
    }
    return w;
}

/* the header (words 20-23) and boot sector header (with the table) of the medium; 0 and a message when it is not
 * partitioned */
static int read_boot(int *hdr, int *bs)
{
    int total, size, kind;

    if (target < 0) {
        if (!os->card_present()) {
            os->puts("No memory card in MEM:\n");
            return 0;
        }
    } else {
        kind = os->disk_layout(target, bs, &size, &total);
        if (kind <= 0) {
            name_target();
            os->puts(kind == 0 ? " has no boot area: partition it with FDISK (D).\n"
                                : " has a damaged boot sector: partition it again with FDISK (D).\n");
            return 0;
        }
        limit = total;
    }
    rd(hdr, 20, 4);
    if (hdr[0] != DFS_MAGIC || hdr[1] != DFS_VERSION_PART ||
        hdr[2] != BOOT_START || hdr[3] < BOOT_HEADER || hdr[3] > BOOT_AREA) {
        name_target();
        os->puts(" has no boot area: partition it with FDISK.\n");
        return 0;
    }
    rd(bs, hdr[2], BOOT_HEADER);
    if (bs[0] != BOOT_MAGIC) {
        name_target();
        os->puts(": the boot sector is damaged: partition it again with FDISK.\n");
        return 0;
    }
    return 1;
}

/* the first boot image area of the table that lies where it should: its table entry, or 0 */
static int *find_area(int *bs, int *number)
{
    int p;
    int *e;

    for (p = 0; p < BOOT_PARTS; p++) {
        e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS;
        if (e[0] == PART_BOOT && e[1] >= PART_FIRST && e[2] > BOOT_IMG_HEADER && e[1] + e[2] <= limit) {
            *number = p + 1;
            return e;
        }
    }
    return 0;
}

static void show(int *bs)
{
    int ah[BOOT_IMG_HEADER];
    int *e;
    int n;

    os->puts("Boot image on ");
    name_target();
    os->puts(": ");
    e = find_area(bs, &n);
    if (bs[3] > 0) {
        os->putd(bs[3]);
        os->puts(" words, ");
        os->puts(bs[1] == BOOT_RELOC ? "relocatable" : "fixed address");
        os->puts(", in the boot sector\n");
    } else if (e != 0) {
        rd(ah, e[1], BOOT_IMG_HEADER);
        if (ah[0] == BOOT_MAGIC && ah[3] > 0 && ah[3] <= e[2] - BOOT_IMG_HEADER) {
            os->putd(ah[3]);
            os->puts(" words, ");
            os->puts(ah[1] == BOOT_RELOC ? "relocatable" : "fixed address");
            os->puts(", in partition ");
            os->putd(n);
            os->puts(" (boot image area)\n");
        } else {
            os->puts("none\n");
        }
    } else {
        os->puts("none\n");
    }
    if (e != 0) {
        os->puts("  boot image area: partition ");
        os->putd(n);
        os->puts(", room for ");
        os->putd(e[2] - BOOT_IMG_HEADER);
        os->puts(" words of image\n");
    }
}

static void install(char *name, int *hdr, int *bs)
{
    int h, bad = 0, i, n, sum, check;
    int nimage, ndata, ncode, ndatar, payload;
    int *pl;
    int *e;
    int hd[BOOT_IMG_HEADER];
    int number = 0, inline_ok;

    h = os->fopen(name, 0);
    if (h < 0) {
        os->print_error();
        return;
    }
    if (word(h, &bad) != MOD_MAGIC || bad) {
        os->fclose(h);
        os->puts(name);
        os->puts(" is not a module file\n");
        return;
    }
    word(h, &bad);                         /* the file format */
    n = word(h, &bad);                     /* kind */
    word(h, &bad);                         /* API version */
    nimage = word(h, &bad);
    ndata = word(h, &bad);
    ncode = word(h, &bad);
    ndatar = word(h, &bad);
    check = word(h, &bad);
    if (bad || n != MOD_KIND_BOOT) {
        os->fclose(h);
        os->puts(name);
        os->puts(bad ? ": bad module header\n"
                     : " is not a boot image (build it with v32mod -b)\n");
        return;
    }
    if (nimage < 5 || ncode < 0 || ndatar < 0 || ndata < 1 ||
        nimage > 1000000 || ncode > 1000000 || ndatar > 1000000 ||
        ndata > 1000000) {
        os->fclose(h);
        os->puts(name);
        os->puts(": bad module header\n");
        return;
    }
    payload = 4 + nimage + ncode + ndatar;
    inline_ok = BOOT_HEADER + payload <= BOOT_AREA;
    e = 0;
    if (!inline_ok) {
        e = find_area(bs, &number);
        if (e == 0 || e[2] < BOOT_IMG_HEADER + payload) {
            os->fclose(h);
            os->puts("The boot image is too large: ");
            os->putd(payload);
            os->puts(" words; the boot sector holds ");
            os->putd(BOOT_AREA - BOOT_HEADER);
            if (e == 0) {
                os->puts(", and there is no boot image area.\nMake one: FDISK (P or D), answer B for one partition.\n");
            } else {
                os->puts(", and the boot image area (partition ");
                os->putd(number);
                os->puts(") holds ");
                os->putd(e[2] - BOOT_IMG_HEADER);
                os->puts(".\n");
            }
            return;
        }
    }
    pl = (int *)os->malloc(payload);
    if (pl == 0) {
        os->fclose(h);
        os->puts("Not enough memory\n");
        return;
    }
    /* the module's own checksum covers the image and the lists */
    sum = 0;
    for (i = 0; i < nimage + ncode + ndatar && !bad; i++) {
        n = word(h, &bad);
        pl[4 + i] = n;
        sum += n;
    }
    os->fclose(h);
    if (bad || sum != check) {
        os->free(pl);
        os->puts(name);
        os->puts(": damaged module file\n");
        return;
    }
    pl[0] = nimage;                        /* the payload begins with these four */
    pl[1] = ndata;
    pl[2] = ncode;
    pl[3] = ndatar;
    sum = 0;
    for (i = 0; i < payload; i++)
        sum += pl[i];
    hd[0] = BOOT_MAGIC;
    hd[1] = BOOT_RELOC;
    hd[2] = 0;                             /* load address: the BIOS chooses */
    hd[3] = payload;
    hd[4] = 0;                             /* entry: offset 0 of the image */
    hd[5] = sum;
    hd[6] = 0;
    hd[7] = 0;
    /* the payload first, then the header that says it is there */
    if (inline_ok) {
        if (!wr(pl, hdr[2] + BOOT_HEADER, payload)) {
            os->free(pl);
            return;
        }
        for (i = 0; i < BOOT_IMG_HEADER; i++)
            bs[i] = hd[i];                 /* the partition table stays: it is in bs[] already */
        wr(bs, hdr[2], BOOT_HEADER);
        hdr[3] = BOOT_HEADER + payload;
        wr(hdr + 3, 23, 1);
    } else {
        if (!wr(pl, e[1] + BOOT_IMG_HEADER, payload) || !wr(hd, e[1], BOOT_IMG_HEADER)) {
            os->free(pl);
            return;
        }
        for (i = 2; i < BOOT_IMG_HEADER; i++)              /* the boot sector holds no image of its own */
            bs[i] = 0;
        wr(bs, hdr[2], BOOT_HEADER);
        hdr[3] = BOOT_HEADER;
        wr(hdr + 3, 23, 1);
    }
    os->free(pl);
    os->puts("Boot image installed on ");
    name_target();
    os->puts(": ");
    os->putd(payload);
    os->puts(inline_ok ? " words.\n" : " words, in the boot image area.\n");
}

static void remove_image(int *hdr, int *bs)
{
    int i, n;
    int *e;
    int zero[BOOT_IMG_HEADER];

    for (i = 2; i < BOOT_IMG_HEADER; i++)
        bs[i] = 0;
    wr(bs, hdr[2], BOOT_HEADER);
    hdr[3] = BOOT_HEADER;
    wr(hdr + 3, 23, 1);
    e = find_area(bs, &n);
    if (e != 0) {
        for (i = 0; i < BOOT_IMG_HEADER; i++)
            zero[i] = 0;
        wr(zero, e[1], BOOT_IMG_HEADER);
    }
    os->puts("Boot image removed from ");
    name_target();
    os->puts(".\n");
}

/* the word of `s` at i up to a blank, copied into `out` (at most 63 characters); the index after it */
static int token(char *s, int i, char *out)
{
    int j = 0;

    while (s[i] != '\0' && s[i] != ' ' && s[i] != '\t') {
        if (j < 63)
            out[j++] = s[i];
        i++;
    }
    out[j] = '\0';
    while (s[i] == ' ' || s[i] == '\t')
        i++;
    return i;
}

static int is_device(char *w)
{
    int n = 0;

    while (w[n] != '\0')
        n++;
    return n > 1 && w[n - 1] == ':';
}

void main(void)
{
    int hdr[4];
    int bs[BOOT_HEADER];
    char *a = os->args;
    char w1[64];
    char w2[64];
    char dev[16];
    char *file;
    int i = 0, n, d;

    while (a[i] == ' ' || a[i] == '\t')
        i++;
    w1[0] = '\0';
    w2[0] = '\0';
    i = token(a, i, w1);
    token(a, i, w2);
    if (w2[0] != '\0' && !is_device(w1) && is_device(w2)) {     /* SYS file DISK: */
        scopy(dev, w2);
        scopy(w2, w1);
        scopy(w1, dev);
    }
    file = w1;
    if (is_device(w1)) {
        n = 0;
        while (w1[n] != ':' && n < 14) {
            dev[n] = upch(w1[n]);
            n++;
        }
        dev[n] = '\0';
        d = dos_dev_by_name(dev);
        if (d < 0 || (!DOS_DEV_IS_DISK(d) && d != DOS_DEV_MEM)) {
            os->puts("SYS: the target must be MEM: or a host disk (DISK: .. DISK8:)\n");
            return;
        }
        if (d != DOS_DEV_MEM)
            target = d;
        file = w2;
    }
    if (!read_boot(hdr, bs))
        return;
    if (file[0] == '\0')
        show(bs);
    else if (file[0] == '/' && (file[1] == 'R' || file[1] == 'r') && file[2] == '\0')
        remove_image(hdr, bs);
    else
        install(file, hdr, bs);
}
