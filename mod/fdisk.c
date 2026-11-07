/* ****************************************************************************
 *  fdisk.c -- FDISK: the devices, the memory card's partitions, as a loadable
 *  PROGRAM (C:\DOS\FDISK.COM). Needs API version 10.
 *
 *    FDISK      shows the devices (MEM:, MEM2:..., RAM disks, C:, B:) and asks
 *               what to do:
 *                 M, 2-8, R   prepare (format) MEM:, MEM2:..MEM8: or RAM:
 *                 P               partition the card: 1-8 volumes of chosen
 *                                 sizes, each word- or byte-addressed
 *                 T               the card's partition table, entry by entry
 *                                 (and those of the host disks)
 *                 D               partition a host disk (DISK:..DISK8:): 0-8 volumes,
 *                                 each word- or byte-addressed (API version 15)
 *               ENTER leaves FDISK.
 *
 *  The device list is the one the boot banner prints (os->show_devices).
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"
#include "partok.h"

static char *dfs_signature = "V32DOS DISK V1";

static int key(void)
{
    int c;

    os->flush();
    do {
        c = os->getkey();
    } while ((c >= 1 && c <= 4) || (c >= 14 && c <= 25));       /* not the arrows and F keys */
    return c;
}

static int is_ram(int device)
{
    return os->is_ram(device);
}

/* Is the card partitioned? If so the boot sector's first BOOT_HEADER words
 * are left in bs[] and its size in words in *bootsz. 0: a plain card (or none),
 * -1: the header says "partitioned" but the boot sector is bad. */
static int card_read_boot(int *bs, int *bootsz)
{
    char sig[20];
    int hdr[4];
    int i, ended = 0, expected;

    if (!os->card_present())
        return 0;
    os->card_read(sig, 0, 20);
    for (i = 0; i < 20; i++) {
        expected = 0;
        if (!ended) {
            expected = dfs_signature[i];
            if (expected == '\0')
                ended = 1;
        }
        if (sig[i] != expected)
            return 0;
    }
    os->card_read((char *)hdr, 20, 4);
    if (hdr[0] != DFS_MAGIC || hdr[1] != DFS_VERSION_PART)
        return 0;
    if (hdr[2] != BOOT_START || hdr[3] < BOOT_HEADER || hdr[3] > BOOT_AREA)
        return -1;
    os->card_read((char *)bs, hdr[2], BOOT_HEADER);
    if (bs[0] != BOOT_MAGIC)
        return -1;
    *bootsz = hdr[3];
    return 1;
}

/* A size typed at FDISK: digits, then K (x 1024) or nothing (words); ENTER
 * alone is 0, "an equal share". -1 if it is not a size. */
static int fdisk_size(char *s, int max)
{
    int n = 0, i = 0;

    while (s[i] == ' ')
        i++;
    if (s[i] == '\0')
        return 0;
    if (s[i] < '0' || s[i] > '9')
        return -1;
    while (s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        if (n > 300000000)
            return -1;
        i++;
    }
    if (s[i] == 'k' || s[i] == 'K') {
        n *= 1024;
        i++;
    }
    while (s[i] == ' ')
        i++;
    if (s[i] != '\0' || n > max)
        return -1;
    return n;
}

/* Ask for the size of partition `name` (a volume), for a boot image area when B is typed (once), or for a v32nix volume
 * when N is typed: *size and *mode say which (0, 2, 3). 0 if it is not a size. `max` is the largest size. */
static int ask_part(char *name, int *size, int *mode, int *area, int max)
{
    char line[24];
    int n, i = 0;

    printf("  %s ? ", name);
    os->flush();
    os->getline(line, 24);
    while (line[i] == ' ')
        i++;
    if ((line[i] == 'b' || line[i] == 'B') && line[i + 1] == '\0') {
        if (*area) {
            printf("There is one boot image area already. ");
            return 0;
        }
        printf("      boot image area: size (words, or K; at least %d K)? ", PART_BOOT_MIN / 1024);
        os->flush();
        os->getline(line, 24);
        n = fdisk_size(line, max);
        if (n < PART_BOOT_MIN)
            return 0;
        *size = n;
        *mode = 2;
        *area = 1;
        return 1;
    }
    if ((line[i] == 'n' || line[i] == 'N') && line[i + 1] == '\0') {
        printf("      v32nix volume: size (words, or K, ENTER = an equal share; at least %d K)? ", PART_MIN / 1024);
        os->flush();
        os->getline(line, 24);
        n = fdisk_size(line, max);
        if (n < 0 || (n > 0 && n < PART_MIN))
            return 0;
        *size = n;
        *mode = 3;
        return 1;
    }
    n = fdisk_size(line, max);
    if (n < 0 || (n > 0 && n < PART_MIN))
        return 0;
    *size = n;
    *mode = 0;
    return 1;
}

/* P: lay the card out as one plain volume or as 1-8 partitions, each of a
 * size typed in or an equal share of what is left */
static void fdisk_partition(void)
{
    int c, count, i, k, area = 0, nix;
    int size[DOS_VOLUMES];
    int mode[DOS_VOLUMES];
    char num[24];

    if (dfs_state[DOS_DEV_MEM] == DOS_ST_NOCARD) {
        printf("No memory card in MEM:\n");
        return;
    }
    printf("\nPartition the memory card\n");
    printf("  0      one plain volume, MEM:, no boot area and no settings\n");
    printf("  1 - 8  a settings block, a boot area and that many volumes:\n");
    printf("         MEM:, MEM2:, MEM3:... up to MEM8:\n");
    printf("A boot image and the BIOS settings are kept; all files are lost.\n");
    printf("Number of partitions (0-8, ENTER to cancel)? ");
    c = key();
    if (c < '0' || c > '8') {
        printf("\nCancelled.\n");
        return;
    }
    count = c - '0';
    printf("%d\n", count);
    for (i = 0; i < DOS_VOLUMES; i++) {
        size[i] = 0;
        mode[i] = 0;
    }
    if (count > 0) {
        os->comma_num(CARD_USABLE - PART_FIRST, num);
        printf("The partitions share %s words. Type a size (words, or K for\n", num);
        printf("1024 words; at least %d K) or ENTER for an equal share of the rest.\n",
               PART_MIN / 1024);
        printf("B instead of a size: a boot image area (for images over %d words).\n",
               BOOT_AREA - BOOT_HEADER);
        printf("N instead of a size: a v32nix volume (V32DOS leaves it alone).\n");
        k = 0;
        for (i = 0; i < count; i++) {
            if (!ask_part(dfs_devname(DOS_VOL_DEV(k)), &size[i], &mode[i], &area, CARD_WORDS)) {
                printf("That is not a size. Cancelled.\n");
                return;
            }
            if (mode[i] == 2 || mode[i] == 3)
                continue;
            k++;
            if (os->driver_serving(DOS_DEV_MEM, 0)) {
                printf("      byte-addressed (Y/N, ENTER = N)? ");
                c = key();
                mode[i] = (c == 'y' || c == 'Y') ? 1 : 0;
                printf("%c\n", mode[i] ? 'Y' : 'N');
            }
        }
    }
    printf("All data on the memory card will be lost! Proceed (Y/N)? ");
    c = key();
    if (c != 'y' && c != 'Y') {
        printf("N\nCancelled.\n");
        return;
    }
    printf("Y\n");
    nix = 0;
    for (i = 0; i < count; i++)
        if (mode[i] == 3)
            nix++;
    if (os->partition(count, size, mode))
        printf("Card prepared: %d volume(s)%s%s.\n", count == 0 ? 1 : count - area - nix, area ? " and a boot image area" : "",
               nix ? " and a v32nix volume" : "");
    else
        printf("The card could not be prepared (the sizes do not fit?).\n");
}

/* T: the partition table of the memory card, entry by entry, and where each volume lives */
static void fdisk_table(void)
{
    int bs[BOOT_HEADER];
    int bootsz, p, k, v, d, n;
    int *e;
    char num[24];
    char num2[24];
    char kind[24];

    if (!os->card_present()) {
        printf("No memory card in MEM:\n");
        return;
    }
    n = card_read_boot(bs, &bootsz);
    os->comma_num(CARD_USABLE, num);
    if (n == 0) {
        printf("The card is not partitioned: one volume, MEM:, words 0..%d (%s words).\n",
               CARD_USABLE - 1, num);
        printf("P partitions it (a settings block, a boot area and up to eight volumes).\n");
        return;
    }
    if (n < 0) {
        printf("The card says it is partitioned, but its boot sector is damaged.\n");
        printf("P partitions it again.\n");
        return;
    }
    printf("Partitioned card (layout v4): %s words usable + a %d-word v32dev mailbox\n",
           num, CARD_V32DEV);
    printf("  words %d..%d  header, BIOS settings (%d words)\n", 0, BOOT_START - 1, SET_WORDS);
    printf("  words %d..%d  boot sector (%d words used)\n", BOOT_START, BOOT_START + bootsz - 1,
           bootsz);
    printf("\n  #  type      volume  addressing  first word    words  of the card\n");
    k = 0;
    for (p = 0; p < BOOT_PARTS; p++) {
        e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS;
        if (e[0] == PART_NONE)
            continue;
        os->comma_num(e[1], num);
        os->comma_num(e[2], num2);
        if (e[0] == PART_DFS) {
            scopy(kind, "V32DOS");
            if (!part_mountable(bs, bootsz, p, CARD_USABLE)) {
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (ignored: out of range or overlapping)\n",
                       p + 1, kind, "-", "-", num, num2);
            } else if (k < DOS_VOLUMES) {
                d = DOS_VOL_DEV(k);
                k++;
                v = 0;
                os->card_read((char *)&v, e[1] + 21, 1);
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  %d%%\n", p + 1, kind, dfs_devname(d),
                       v == DFS_VERSION_BYTE ? "byte" : v == DFS_VERSION_SPACE ? "compressed" :
                       v == DFS_VERSION ? "word" : dfs_state[d] == DOS_ST_BLANK ? "blank" : "?",
                       num, num2, (int)(e[2] / (CARD_USABLE / 100)));
            } else {
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (not mounted: V32DOS has 8 volumes)\n",
                       p + 1, kind, "-", "-", num, num2);
            }
        } else if (e[0] == PART_BOOT) {
            printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (boot image area, SYS fills it)\n", p + 1, "bootimg",
                   "-", "-", num, num2);
        } else if (e[0] == PART_NIX) {
            printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (v32nix's, left alone)\n", p + 1, "v32nix",
                   "-", "-", num, num2);
        } else if (e[0] == PART_V32DEV) {
            printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (v32dev's, left alone)\n", p + 1, "v32dev",
                   "-", "-", num, num2);
        } else {
            printf(" %2d  type %-3d  %-6s  %-10s  %10s %8s\n", p + 1, e[0], "-", "-", num, num2);
        }
    }
    if (k == 0)
        printf("  (no V32DOS volumes: P partitions the card)\n");
}

/* the first volume of every host disk, one per disk, in slot order */
static int disk_heads(int *heads)
{
    int i, n = 0, k, j, devs[DOS_DISKS], seen, m;

    for (i = 0; i < DOS_DISKS; i++) {
        m = os->disk_volumes(DOS_DISK_DEV(i), devs);
        if (m < 1)
            continue;
        seen = 0;
        for (k = 0; k < n; k++)
            if (heads[k] == devs[0])
                seen = 1;
        if (!seen) {
            heads[n++] = devs[0];
            (void)j;
        }
    }
    return n;
}

/* T for the host disks: how each one is laid out */
static void disk_table(void)
{
    int heads[DOS_DISKS];
    int devs[DOS_DISKS];
    int bs[BOOT_HEADER];
    int bootsz, total, n, h, m, i, kind;
    char num[24];

    n = disk_heads(heads);
    for (h = 0; h < n; h++) {
        m = os->disk_volumes(heads[h], devs);
        kind = os->disk_layout(heads[h], bs, &bootsz, &total);
        os->comma_num(total, num);
        printf("\nHost disk %s: %s words, ", dfs_devname(heads[h]), num);
        if (kind == 1)
            printf("partitioned, %d volume(s):", m);
        else if (kind == 0)
            printf("one plain volume:");
        else
            printf("damaged table (D partitions it again):");
        for (i = 0; i < m; i++)
            printf(" %s", dfs_devname(devs[i]));
        printf("\n");
        if (kind == 1)
            for (i = 0; i < BOOT_PARTS; i++) {
                int *e = bs + BOOT_PART_AT + i * BOOT_PART_WORDS;

                if (e[0] != PART_NONE)
                    printf("  #%d  type %d  first word %d  %d words%s\n", i + 1, e[0], e[1], e[2],
                           e[0] == PART_BOOT ? "  (boot image area)" :
                           e[0] == PART_NIX ? "  (v32nix volume)" :
                           e[0] == PART_DFS && !part_mountable(bs, bootsz, i, total) ?
                           "  (ignored)" : "");
            }
    }
}

/* D: partition a host disk */
static void fdisk_disk(void)
{
    int heads[DOS_DISKS];
    int c, n, h, count, i, k, area = 0;
    int size[DOS_VOLUMES];
    int mode[DOS_VOLUMES];
    char name[16];

    n = disk_heads(heads);
    if (n == 0) {
        printf("No host disk (V32DEV registers them; run V32DEV).\n");
        return;
    }
    printf("\nPartition a host disk. Disks:");
    for (h = 0; h < n; h++)
        printf(" %d=%s", h + 1, dfs_devname(heads[h]));
    printf("\nWhich (1-%d, ENTER to cancel)? ", n);
    c = key();
    if (c < '1' || c > '0' + n) {
        printf("\nCancelled.\n");
        return;
    }
    h = c - '1';
    printf("%c\n", c);
    printf("Number of partitions (0-8; 0 = one plain volume, ENTER to cancel)? ");
    c = key();
    if (c < '0' || c > '8') {
        printf("\nCancelled.\n");
        return;
    }
    count = c - '0';
    printf("%d\n", count);
    for (i = 0; i < DOS_VOLUMES; i++) {
        size[i] = 0;
        mode[i] = 0;
    }
    if (count > 0) {
        printf("Type a size for each (words, or K for 1024 words; at least %d K) or ENTER\n",
               PART_MIN / 1024);
        printf("for an equal share of the rest. B instead of a size makes one boot image area\n");
        printf("(for a boot image over %d words). N makes a v32nix volume (V32DOS leaves it alone).\n",
               BOOT_AREA - BOOT_HEADER);
    }
    k = 0;
    for (i = 0; i < (count > 0 ? count : 1); i++) {
        if (count > 0) {
            sprintf(name, "volume %d", k + 1);
            if (!ask_part(name, &size[i], &mode[i], &area, 1000000000)) {
                printf("That is not a size. Cancelled.\n");
                return;
            }
            if (mode[i] == 2 || mode[i] == 3)
                continue;
        }
        k++;
        if (os->driver_serving(DOS_DEV_DISK, 0)) {
            printf("      byte-addressed (Y/N, ENTER = N)? ");
            c = key();
            mode[i] = (c == 'y' || c == 'Y') ? 1 : 0;
            printf("%c\n", mode[i] ? 'Y' : 'N');
        }
    }
    printf("All data on %s and its volumes will be lost! Proceed (Y/N)? ", dfs_devname(heads[h]));
    c = key();
    if (c != 'y' && c != 'Y') {
        printf("N\nCancelled.\n");
        return;
    }
    printf("Y\n\nPreparing the host disk (this can take a while) ");
    os->flush();
    if (os->disk_partition(heads[h], count, size, mode)) {
        printf("\n\nHost disk prepared%s. ", area ? " (with a boot image area)" : "");
        os->show_devices();
    } else {
        printf("\n\nThe disk could not be prepared: ");
        os->print_error();
    }
}

void main(void)
{
    int c, device;

    printf("\nV32DOS device setup\n");
    for (;;) {
        os->remount();            /* pick up a card inserted meanwhile */
        printf("\n");
        os->show_devices();
        printf("\nM,2-8,R = prepare MEM:/MEM2:..MEM8:/RAM:   P = partition   T = table\n");
        printf("D = partition a host disk (DISK:..DISK8:)\n");
        printf("Which (ENTER to leave FDISK)? ");
        c = key();
        if (c == 13 || c == 10 || c == 27) {
            printf("\n");
            return;
        }
        if (c == 'p' || c == 'P') {
            printf("P\n");
            fdisk_partition();
            continue;
        }
        if (c == 't' || c == 'T') {
            printf("T\n\n");
            fdisk_table();
            disk_table();
            continue;
        }
        if (c == 'd' || c == 'D') {
            printf("D\n");
            fdisk_disk();
            continue;
        }
        if (c == 'm' || c == 'M')
            device = DOS_DEV_MEM;
        else if (c == 'r' || c == 'R')
            device = DOS_DEV_RAM;
        else if (c >= '2' && c <= '8')
            device = DOS_VOL_DEV(c - '1');
        else {
            printf("\n");
            continue;
        }
        printf("%s\n", dfs_devname(device));
        if (dfs_state[device] == DOS_ST_NOCARD) {
            printf("No memory card in %s\n", dfs_devname(device));
            continue;
        }
        if (dfs_state[device] == DOS_ST_ABSENT && !is_ram(device)) {
            printf("%s is not a volume of this card (P partitions the card)\n",
                   dfs_devname(device));
            continue;
        }
        printf("All data on %s will be lost! Proceed (Y/N)? ", dfs_devname(device));
        c = key();
        if (c == 'y' || c == 'Y') {
            printf("Y\n");
            os->format(device, -1, -1);
            printf("%s prepared (%s-addressed).\n", dfs_devname(device), dfs_unit(device));
        } else {
            printf("N\nFormat cancelled.\n");
        }
    }
}
