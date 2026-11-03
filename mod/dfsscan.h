/* ****************************************************************************
 *  dfsscan.h -- reading a volume's directory as a map of the space, for CHKDSK and DEFRAG.
 *  Include after dosmod.h (and modio.h).
 *
 *  A V32DFS volume is a table of DFS_ENTRIES directory entries and, after it, the files: each a
 *  single run of units (words, or bytes on a byte-addressed volume) that starts where its entry
 *  says. Nothing else records which units are free: the free space is whatever no entry covers. So
 *  both tools work from the directory alone:
 *
 *      scan_files()   the entries that hold data and lie inside the volume, in order of start
 *      scan_holes()   the gaps between them: how many, how big, the lowest, the largest
 *
 *  A file is never "fragmented" (it is one run); what fragments is the free space. DEFRAG's job is
 *  to gather the files at the bottom so that the free space is one run at the top.
 * ****************************************************************************/

#define SC_MAXHOLES (DFS_ENTRIES + 2)

static int sc_dev;                      /* the volume */
static int sc_data;                     /* its first data unit */
static int sc_total;                    /* its size in units: the data area ends here */
static int sc_idx[DFS_ENTRIES];         /* entries that hold data, in order of start */
static int sc_n;                        /* ...and how many */
static int sc_hole_at[SC_MAXHOLES];     /* gaps: first unit, */
static int sc_hole_len[SC_MAXHOLES];    /* ...length */
static int sc_holes;                    /* ...and how many (the last one may be the space above the last file) */
static int sc_free;                     /* units in all the gaps */
static int sc_largest;                  /* the longest gap */

#define SC_ENTRY(i) (dfs_dir[sc_dev][i])

/* does entry i hold a file's data, all of it inside the volume? */
static int scan_holds_data(int i)
{
    struct dfs_entry *e = &SC_ENTRY(i);

    if (e->path[0] == '\0' || e->size <= 0)
        return 0;
    if (e->start < sc_data || e->start > sc_total - e->size)
        return 0;
    return 1;
}

static void scan_open(int device)
{
    sc_dev = device;
    sc_data = os->data_start(device);
    sc_total = os->total_units(device);
}

static void scan_files(void)
{
    int i, j;

    sc_n = 0;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (!scan_holds_data(i))
            continue;
        /* insertion sort by start (192 entries at most) */
        j = sc_n;
        while (j > 0 && SC_ENTRY(sc_idx[j - 1]).start > SC_ENTRY(i).start) {
            sc_idx[j] = sc_idx[j - 1];
            j--;
        }
        sc_idx[j] = i;
        sc_n++;
    }
}

/* the gaps between the files (after scan_files); files that overlap each other do not make a gap */
static void scan_holes(void)
{
    int i, pos, s, e;

    sc_holes = 0;
    sc_free = 0;
    sc_largest = 0;
    pos = sc_data;
    for (i = 0; i < sc_n; i++) {
        s = SC_ENTRY(sc_idx[i]).start;
        e = s + SC_ENTRY(sc_idx[i]).size;
        if (s > pos) {
            sc_hole_at[sc_holes] = pos;
            sc_hole_len[sc_holes] = s - pos;
            sc_free += s - pos;
            if (s - pos > sc_largest)
                sc_largest = s - pos;
            sc_holes++;
        }
        if (e > pos)
            pos = e;
    }
    if (sc_total > pos) {
        sc_hole_at[sc_holes] = pos;
        sc_hole_len[sc_holes] = sc_total - pos;
        sc_free += sc_total - pos;
        if (sc_total - pos > sc_largest)
            sc_largest = sc_total - pos;
        sc_holes++;
    }
}

/* how scattered the free space is, 0 (one run) to 99: the share of it outside the largest gap */
static int scan_fragmentation(void)
{
    if (sc_free <= 0)
        return 0;
    return 100 - (sc_largest * 100) / sc_free;
}

/* "MEM:" or "RAM" ... at tail[*pos]: the device number, or -1 when it is not a device name. *pos moves past it. */
static int scan_device_arg(char *tail, int *pos)
{
    char name[16];
    int i = *pos, j = 0;
    int d;

    while (tail[i] != '\0' && tail[i] != ':' && tail[i] != ' ' && tail[i] != '/' && tail[i] != '\t') {
        if (j >= 14)
            return -1;
        name[j++] = upch(tail[i]);
        i++;
    }
    name[j] = '\0';
    if (j == 0)
        return -1;
    d = dos_dev_by_name(name);
    if (d < 0)
        return -1;
    if (tail[i] == ':')
        i++;
    *pos = i;
    return d;
}
