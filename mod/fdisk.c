/* ****************************************************************************
 *  fdisk.c -- FDISK: the devices, the memory card's partitions, as a loadable
 *  PROGRAM (C:\DOS\FDISK.COM). Needs API version 10.
 *
 *    FDISK      shows the devices (MEM:, MEM2:..., RAM disks, C:, B:) and asks
 *               what to do:
 *                 M, 2, 3, 4, R   prepare (format) MEM:, MEM2:..MEM4: or RAM:
 *                 P               partition the card: 1-4 volumes of chosen
 *                                 sizes, each word- or byte-addressed
 *                 T               the card's partition table, entry by entry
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
static int fdisk_size(char *s)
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
        if (n > 300000)
            return -1;
        i++;
    }
    if (s[i] == 'k' || s[i] == 'K') {
        n *= 1024;
        i++;
    }
    while (s[i] == ' ')
        i++;
    if (s[i] != '\0' || n > CARD_WORDS)
        return -1;
    return n;
}

/* P: lay the card out as one plain volume or as 1-4 partitions, each of a
 * size typed in or an equal share of what is left */
static void fdisk_partition(void)
{
    int c, count, i, n;
    int size[DOS_VOLUMES];
    int mode[DOS_VOLUMES];
    char line[24];
    char num[24];

    if (dfs_state[DOS_DEV_MEM] == DOS_ST_NOCARD) {
        printf("No memory card in MEM:\n");
        return;
    }
    printf("\nPartition the memory card\n");
    printf("  0      one plain volume, MEM:, no boot area and no settings\n");
    printf("  1 - 4  a settings block, a boot area and that many volumes:\n");
    printf("         MEM:, MEM2:, MEM3:, MEM4:\n");
    printf("A boot image and the BIOS settings are kept; all files are lost.\n");
    printf("Number of partitions (0-4, ENTER to cancel)? ");
    c = key();
    if (c < '0' || c > '4') {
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
        for (i = 0; i < count; i++) {
            printf("  %s ? ", dfs_devname(i == 0 ? DOS_DEV_MEM : DOS_DEV_MEM2 + i - 1));
            os->flush();
            os->getline(line, 24);
            n = fdisk_size(line);
            if (n < 0 || (n > 0 && n < PART_MIN)) {
                printf("That is not a size. Cancelled.\n");
                return;
            }
            size[i] = n;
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
    if (os->partition(count, size, mode))
        printf("Card prepared: %d volume(s).\n", count == 0 ? 1 : count);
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
        printf("P partitions it (a settings block, a boot area and up to four volumes).\n");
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
            if (!part_mountable(bs, bootsz, p)) {
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (ignored: out of range or overlapping)\n",
                       p + 1, kind, "-", "-", num, num2);
            } else if (k < DOS_VOLUMES) {
                d = k == 0 ? DOS_DEV_MEM : DOS_DEV_MEM2 + k - 1;
                k++;
                v = 0;
                os->card_read((char *)&v, e[1] + 21, 1);
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  %d%%\n", p + 1, kind, dfs_devname(d),
                       v == DFS_VERSION_BYTE ? "byte" : v == DFS_VERSION_SPACE ? "compressed" :
                       v == DFS_VERSION ? "word" : dfs_state[d] == DOS_ST_BLANK ? "blank" : "?",
                       num, num2, (int)(e[2] / (CARD_USABLE / 100)));
            } else {
                printf(" %2d  %-8s  %-6s  %-10s  %10s %8s  (not mounted: V32DOS has 4 volumes)\n",
                       p + 1, kind, "-", "-", num, num2);
            }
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

void main(void)
{
    int c, device;

    printf("\nV32DOS device setup\n");
    for (;;) {
        os->remount();            /* pick up a card inserted meanwhile */
        printf("\n");
        os->show_devices();
        printf("\nM,2-4,R = prepare MEM:/MEM2:..MEM4:/RAM:   P = partition   T = table\n");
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
            continue;
        }
        if (c == 'm' || c == 'M')
            device = DOS_DEV_MEM;
        else if (c == 'r' || c == 'R')
            device = DOS_DEV_RAM;
        else if (c == '2')
            device = DOS_DEV_MEM2;
        else if (c == '3')
            device = DOS_DEV_MEM3;
        else if (c == '4')
            device = DOS_DEV_MEM4;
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
