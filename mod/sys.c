/* ****************************************************************************
 *  sys.c -- the SYS command: install a boot image on the memory card.
 *
 *    SYS file       copy the boot image `file` (built with v32mod -b) into the
 *                   card's boot sector, where the BIOS looks for it
 *    SYS            show what is installed
 *    SYS /R         remove the boot image (the volumes stay as they are)
 *
 *  Needs a partitioned card (FDISK, P), whose header points at the boot
 *  sector (docs/BOOT.md). Only the boot sector's header fields, its payload
 *  and the size word of the card header change; the partition table stays.
 *  A program module: nothing here but the API table (mod/dosmod.h).
 * ****************************************************************************/

#include "dosmod.h"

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

/* the card's header (words 20-23) and boot sector header; 0 and a message
 * when the card is not partitioned */
static int read_boot(int *hdr, int *bs)
{
    if (!os->card_present()) {
        os->puts("No memory card in MEM:\n");
        return 0;
    }
    os->card_read((char *)hdr, 20, 4);
    if (hdr[0] != DFS_MAGIC || hdr[1] != DFS_VERSION_PART ||
        hdr[2] != BOOT_START || hdr[3] < BOOT_HEADER || hdr[3] > BOOT_AREA) {
        os->puts("The memory card has no boot area: partition it with FDISK (P).\n");
        return 0;
    }
    os->card_read((char *)bs, hdr[2], BOOT_HEADER);
    if (bs[0] != BOOT_MAGIC) {
        os->puts("The card's boot sector is damaged: partition it again with FDISK (P).\n");
        return 0;
    }
    return 1;
}

static void show(int *bs)
{
    os->puts("Boot image: ");
    if (bs[3] <= 0) {
        os->puts("none\n");
        return;
    }
    os->putd(bs[3]);
    os->puts(" words, ");
    os->puts(bs[1] == BOOT_RELOC ? "relocatable" : "fixed address");
    os->putc('\n');
}

static void install(char *name, int *hdr, int *bs)
{
    int h, bad = 0, i, n, sum, check;
    int nimage, ndata, ncode, ndatar, payload;
    int *sec;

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
        nimage > BOOT_AREA || ncode > BOOT_AREA || ndatar > BOOT_AREA ||
        ndata > 65536) {
        os->fclose(h);
        os->puts(name);
        os->puts(": bad module header\n");
        return;
    }
    payload = 4 + nimage + ncode + ndatar;
    if (BOOT_HEADER + payload > BOOT_AREA) {
        os->fclose(h);
        os->puts("The boot image is too large: ");
        os->putd(BOOT_HEADER + payload);
        os->puts(" words, the boot area holds ");
        os->putd(BOOT_AREA);
        os->putc('\n');
        return;
    }
    sec = (int *)os->malloc(BOOT_HEADER + payload);
    if (sec == 0) {
        os->fclose(h);
        os->puts("Not enough memory\n");
        return;
    }
    /* the module's own checksum covers the image and the lists */
    sum = 0;
    for (i = 0; i < nimage + ncode + ndatar && !bad; i++) {
        n = word(h, &bad);
        sec[BOOT_HEADER + 4 + i] = n;
        sum += n;
    }
    os->fclose(h);
    if (bad || sum != check) {
        os->free(sec);
        os->puts(name);
        os->puts(": damaged module file\n");
        return;
    }
    /* the boot sector: keep the partition table, new header and payload */
    for (i = 0; i < BOOT_HEADER; i++)
        sec[i] = bs[i];
    sec[BOOT_HEADER] = nimage;             /* the payload begins with these four */
    sec[BOOT_HEADER + 1] = ndata;
    sec[BOOT_HEADER + 2] = ncode;
    sec[BOOT_HEADER + 3] = ndatar;
    sum = 0;
    for (i = 0; i < payload; i++)
        sum += sec[BOOT_HEADER + i];
    sec[0] = BOOT_MAGIC;
    sec[1] = BOOT_RELOC;
    sec[2] = 0;                            /* load address: the BIOS chooses */
    sec[3] = payload;
    sec[4] = 0;                            /* entry: offset 0 of the image */
    sec[5] = sum;
    sec[6] = 0;
    sec[7] = 0;
    n = BOOT_HEADER + payload;
    os->card_write((char *)sec, hdr[2], n);
    hdr[3] = n;
    os->card_write((char *)(hdr + 3), 23, 1);
    os->free(sec);
    os->puts("Boot image installed: ");
    os->putd(payload);
    os->puts(" words.\n");
}

static void remove_image(int *hdr, int *bs)
{
    int i;

    for (i = 2; i < 8; i++)
        bs[i] = 0;
    os->card_write((char *)bs, hdr[2], BOOT_HEADER);
    hdr[3] = BOOT_HEADER;
    os->card_write((char *)(hdr + 3), 23, 1);
    os->puts("Boot image removed.\n");
}

void main(void)
{
    int hdr[4];
    int bs[BOOT_HEADER];
    char *a = os->args;
    int i = 0;

    while (a[i] == ' ' || a[i] == '\t')
        i++;
    if (!read_boot(hdr, bs))
        return;
    if (a[i] == '\0') {
        show(bs);
        return;
    }
    if (a[i] == '/' && (a[i + 1] == 'R' || a[i + 1] == 'r') && a[i + 2] == '\0') {
        remove_image(hdr, bs);
        return;
    }
    install(a + i, hdr, bs);
}
