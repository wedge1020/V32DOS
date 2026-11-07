/* ****************************************************************************
 *  partok.h -- which entries of a card's partition table are volumes V32DOS mounts.
 *  Included by BOTH the kernel (src/fs.c, dfs_mount_card) and FDISK (mod/fdisk.c), as one
 *  source text, so that the table FDISK prints is the one the kernel mounts.
 *
 *  e is the table entry (type, first word, length, flags, ...). An entry of type 1
 *  (PART_DFS) is a volume V32DOS mounts when it
 *    - lies between the end of the boot sector and `limit` (CARD_USABLE for a card: the v32dev mailbox,
 *      the card's last words, is never ours; the size of a host disk),
 *    - overlaps no entry of type 2 (PART_V32DEV): a v32dev partition anywhere on the card
 *      is v32dev's, nor a boot image area (3) or a v32nix volume (4), and
 *    - overlaps no volume before it in the table (the first of two overlapping ones wins).
 *  Other types are never ours; the table is in bs[] (the boot sector's first BOOT_HEADER words).
 * ****************************************************************************/

static int part_range_ok(int *e, int bootsz, int limit)
{
    return e[1] >= BOOT_START + bootsz && e[2] > 0 && e[1] + e[2] <= limit;
}

static int part_overlap(int *a, int *b)
{
    return a[1] < b[1] + b[2] && b[1] < a[1] + a[2];
}

/* 1 when entry p of the table is a volume V32DOS mounts (see above) */
static int part_mountable(int *bs, int bootsz, int p, int limit)
{
    int q;
    int *e = bs + BOOT_PART_AT + p * BOOT_PART_WORDS;
    int *o;

    if (e[0] != PART_DFS || !part_range_ok(e, bootsz, limit))
        return 0;
    for (q = 0; q < BOOT_PARTS; q++) {
        o = bs + BOOT_PART_AT + q * BOOT_PART_WORDS;
        if ((o[0] == PART_V32DEV || o[0] == PART_BOOT || o[0] == PART_NIX) && o[2] > 0 && part_overlap(e, o))
            return 0;
        if (q < p && o[0] == PART_DFS && part_range_ok(o, bootsz, limit) && part_overlap(e, o))
            return 0;
    }
    return 1;
}
