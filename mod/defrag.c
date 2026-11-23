/* ****************************************************************************
 *  defrag.c -- DEFRAG: gather the files of a volume at its start, so that the free space is one run,
 *  as a loadable PROGRAM (C:\DOS\DEFRAG.COM). Needs API version 17.
 *
 *    DEFRAG [device] [/A] [/Q]
 *
 *  device  the volume (MEM:, MEM2:, RAM:, DISK: ...), the current drive when left out
 *  /A      only look: draw the map, say how scattered the free space is, and leave
 *  /Q      no screen: defragment at once and print a summary (for batch files and pipes)
 *
 *  Without a switch the screen shows the volume as a map of 78 x 18 blocks, each standing for the same
 *  number of units. A block is drawn with the terminal's shade characters 20, 19, 18 and 17 -- a full
 *  block, then three lighter ones -- by how much of it files cover, and blank when it is free. ENTER
 *  starts, ESC stops (at once; nothing is lost, see below). While it works the units being read
 *  are red and the units being written yellow.
 *
 *  Why the free space is what scatters: a file is ONE run of units (src/fs.c), placed first fit, so
 *  deleting and rewriting files leaves gaps between them, and a file wider than every gap does not
 *  fit although the total free space would take it (that is what FREE cannot tell you). DEFRAG moves
 *  files down into the gaps until there is one gap, at the top.
 *
 *  Safe against an interruption (ESC, Ctrl-C, a power cut): a file is first COPIED to where it
 *  is going, checked by reading it back, and only then does its directory entry point there. Until
 *  that single entry is written the old copy is the file; afterwards the new one is. The copy goes
 *  only into free units, so it never overwrites anything that is still needed:
 *    - the usual move is down into the gap below, when the file fits in it;
 *    - when it does not, a smaller file from above takes the gap instead (the one that fills it best);
 *    - when none does, the file steps aside into another gap that fits it and comes back down once
 *      its old place and the gap are one.
 *  If even that is impossible (no gap anywhere is as big as the file) DEFRAG says so and stops.
 *  Compressed volumes (SPACESAVE): SPACESAVE packs its own storage on the card, but the V32DFS volume
 *  inside it is laid out first fit like any other and scatters the same way, so DEFRAG gathers it too.
 *  Two things are different there: a copy only counts as made once the volume has stored it
 *  (volume_sync says so; a full card fails the move and the old copy stays the file), and the units a
 *  file leaves are written with zeros afterwards, because deleted data goes on taking room on the card
 *  until it is overwritten and a block of zeros takes none. At the end the whole free space is cleared
 *  the same way, which gives back the room of files deleted earlier. The read-only disks (C:, B:) have
 *  nothing to do. Do not run it while a program has files open on the volume.
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"
#include "dfsscan.h"

#define MAP_ROW0   3
#define MAP_ROWS   18
#define MAP_COLS   78
#define MAP_COL0   1
#define BLOCKS     (MAP_ROWS * MAP_COLS)

#define SHADE_FULL 20           /* the terminal's shade characters, solid to lightest */
#define SHADE_3    19
#define SHADE_2    18
#define SHADE_1    17

#define INK_USED   DOS_INK(6)   /* cyan */
#define INK_READ   DOS_INK(1)   /* red: being read */
#define INK_WRITE  DOS_INK(3)   /* yellow: being written */
#define INK_GOOD   DOS_INK(2)   /* green */
#define INK_DIM    DOS_INK(8)   /* gray */

static int dev;
static int quiet;                       /* /Q: no screen */
static int upb;                         /* units a block stands for */
static int span;                        /* units in the data area */
static int nblocks;                     /* blocks that exist (the rest of the grid stays blank) */
static int occ[BLOCKS];                 /* units of the block that files cover */
static int mark[BLOCKS];                /* 0, 1 being read, 2 being written */
static int *buf, *chk;
static int chunk;
static int moved_files, moved_units, steps;
static int compressed;                  /* a SPACESAVE volume: free units are cleared (zeros take no room) */
static int cleared_units;               /* ...units of old data cleared */
static char line[100];

/* ---- the picture ------------------------------------------------------------------------------ */

static void map_geometry(void)
{
    span = sc_total - sc_data;
    upb = (span + BLOCKS - 1) / BLOCKS;
    if (upb < 1)
        upb = 1;
    nblocks = (span + upb - 1) / upb;
}

static int block_cap(int b)
{
    int left = span - b * upb;

    return left < upb ? left : upb;
}

/* occupancy of every block, from the directory */
static void map_occupancy(void)
{
    int b, i, s, e, lo, hi, x, y;

    for (b = 0; b < BLOCKS; b++)
        occ[b] = 0;
    for (i = 0; i < sc_n; i++) {
        s = SC_ENTRY(sc_idx[i]).start - sc_data;
        e = s + SC_ENTRY(sc_idx[i]).size;
        for (b = s / upb; b <= (e - 1) / upb && b < nblocks; b++) {
            lo = b * upb;
            hi = lo + upb;
            x = s > lo ? s : lo;
            y = e < hi ? e : hi;
            if (y > x)
                occ[b] += y - x;
        }
    }
}

static int shade_of(int b)
{
    int cap = block_cap(b), pct;

    if (occ[b] <= 0)
        return ' ';
    pct = (int)(((long)occ[b] * 100) / cap);
    if (pct >= 100)
        return SHADE_FULL;
    if (pct >= 67)
        return SHADE_3;
    if (pct >= 34)
        return SHADE_2;
    return SHADE_1;
}

static void draw_block(int b)
{
    int row = MAP_ROW0 + b / MAP_COLS, col = MAP_COL0 + b % MAP_COLS;
    int ink = INK_USED, ch;

    if (b >= nblocks) {
        os->term_set(row, col, ' ');
        return;
    }
    ch = shade_of(b);
    if (mark[b] == 1)
        ink = INK_READ;
    else if (mark[b] == 2) {
        ink = INK_WRITE;
        ch = SHADE_FULL;
    }
    os->term_set(row, col, ch == ' ' ? ' ' : (ch | ink));
}

static void draw_map(void)
{
    int b;

    for (b = 0; b < BLOCKS; b++)
        draw_block(b);
}

static void bar_text(int row, char *s, int attr)
{
    os->term_fill(row, 0, 1, DOS_COLS, ' ' | attr);
    os->term_text(row, 1, s, attr);
}

static void draw_frame(void)
{
    char num[24];
    int title;

    os->cls();
    os->comma_num(span, num);
    sprintf(line, "V32DOS DEFRAG  %s  %s  %s %ss", dfs_devname(dev), os->volume(dev), num, dfs_unit(dev));
    bar_text(0, line, DOS_ATTR_REVERSE);
    title = slen(line);
    /* the block size at the right of the title bar (the legend below has no room for it), if the title leaves room */
    sprintf(line, "1 block = %d %ss", upb, dfs_unit(dev));
    if (title + 3 + slen(line) <= DOS_COLS - 1)
        os->term_text(0, DOS_COLS - 1 - slen(line), line, DOS_ATTR_REVERSE);
    /* the legend */
    os->term_set(1, 1, SHADE_FULL | INK_USED);
    os->term_text(1, 3, "full", 0);
    os->term_set(1, 9, SHADE_3 | INK_USED);
    os->term_set(1, 10, SHADE_2 | INK_USED);
    os->term_set(1, 11, SHADE_1 | INK_USED);
    os->term_text(1, 13, "partly used", 0);
    os->term_text(1, 26, "blank = free", 0);
    os->term_set(1, 40, SHADE_FULL | INK_READ);
    os->term_text(1, 42, "reading", 0);
    os->term_set(1, 51, SHADE_FULL | INK_WRITE);
    os->term_text(1, 53, "writing", 0);
}

static void draw_stats(void)
{
    char a[24], b[24];

    os->comma_num(sc_free, a);
    os->comma_num(sc_largest, b);
    sprintf(line, "Files %d   Gaps %d   Free %s   Largest gap %s   Scattered %d%%", sc_n, sc_holes, a, b,
            scan_fragmentation());
    os->term_fill(21, 0, 1, DOS_COLS, ' ');
    os->term_text(21, 1, line, scan_fragmentation() > 30 ? INK_WRITE : INK_GOOD);
}

static void say(char *s, int attr)
{
    os->term_fill(22, 0, 1, DOS_COLS, ' ');
    os->term_text(22, 1, s, attr);
}

static void keys(char *s)
{
    bar_text(23, s, DOS_ATTR_REVERSE);
}

/* a bar of 30 characters: done solid, the rest the lightest shade */
static void progress(int done, int total)
{
    int i, n = total > 0 ? (int)(((long)done * 30) / total) : 30;

    for (i = 0; i < 30; i++)
        os->term_set(22, 49 + i, i < n ? (SHADE_FULL | INK_GOOD) : (SHADE_1 | INK_DIM));
}

/* ---- analysis and moving --------------------------------------------------------------------- */

static void analyse(void)
{
    scan_files();
    scan_holes();
    if (!quiet) {
        map_occupancy();
        draw_map();
        draw_stats();
    }
}

/* a whole volume of sound entries, or the reason it is not: 0 if it is not fit for DEFRAG */
static int sound_volume(void)
{
    int i, j, bads = 0;
    struct dfs_entry *e, *f;

    for (i = 0; i < DFS_ENTRIES; i++) {
        e = &SC_ENTRY(i);
        if (e->path[0] != '\0' && e->size > 0 && !scan_holds_data(i))
            bads++;
    }
    scan_files();
    for (i = 0; i + 1 < sc_n; i++) {
        e = &SC_ENTRY(sc_idx[i]);
        j = i + 1;
        f = &SC_ENTRY(sc_idx[j]);
        if (f->start < e->start + e->size)
            bads++;
    }
    return bads == 0;
}

/* ESC (full screen only) or Ctrl-C asks DEFRAG to stop: checked wherever it works for long, remembered in user_stop so
 * that every caller up the stack ends as "stopped" (not "a move failed"), and the key is taken off the queue. */
static int user_stop;

static int stop_asked(void)
{
    if (!quiet && os->keyhit() == DOS_KEY_ESC)
        user_stop = 1;
    if (os->breakhit())
        user_stop = 1;
    return user_stop;
}

/* a key that leaves the menu: ESC, Q, or Ctrl-C (getkey gives 3 for it) */
static int quit_key(int key)
{
    return key == DOS_KEY_ESC || key == 'q' || key == 'Q' || key == 3 || os->breakhit();
}

/* mark the blocks of units [lo, hi) (volume units) with m */
static void mark_range(int lo, int hi, int m)
{
    int b, a = lo - sc_data, z = hi - sc_data;

    if (z <= a)
        return;
    for (b = a / upb; b <= (z - 1) / upb && b < nblocks; b++)
        mark[b] = m;
}

/* A compressed volume: write zeros over the free units from .. to-1 where they still hold old data, so that it stops
 * taking room on the card. 1 done, 0 a failure or Ctrl-C (nothing is lost: the units are free either way). */
static int clear_units(int from, int to)
{
    int n, i, nz;

    while (from < to) {
        n = to - from < chunk ? to - from : chunk;
        if (!os->unit_read(dev, chk, from, n))
            return 0;
        nz = 0;
        for (i = 0; i < n; i++)
            if (chk[i] != 0)
                nz++;
        if (nz > 0) {
            for (i = 0; i < n; i++)
                buf[i] = 0;
            if (!os->unit_write(dev, buf, from, n))
                return 0;
            cleared_units += nz;
        }
        from += n;
        if (stop_asked())
            return 0;
    }
    return 1;
}

/* the whole free space of a compressed volume, cleared (files deleted before DEFRAG ran still take room) */
static int clear_free(void)
{
    int h, ok = 1;

    scan_files();
    scan_holes();
    if (!quiet)
        say("Clearing the free space: deleted data still takes room on the card...", 0);
    for (h = 0; h < sc_holes && ok; h++)
        ok = clear_units(sc_hole_at[h], sc_hole_at[h] + sc_hole_len[h]);
    return os->volume_sync(dev) && ok;
}

/* Copy the file of entry e to `dst`, then point the entry there. 1 done, 0 stopped by the user, -1 a failure
 * (the old copy is still the file). dst .. dst+size must be free (or the file's own old units below
 * dst, which a caller only passes when they do not overlap: dst + size <= start, or dst >= start + size). */
static int move_file(int e, int dst)
{
    struct dfs_entry *en = &SC_ENTRY(e);
    int src = en->start, size = en->size, done = 0, n, i, b;
    char a[24];

    if (!quiet) {
        os->comma_num(size, a);
        sprintf(line, "Moving %s  (%s %ss)", en->path, a, dfs_unit(dev));
        say(line, 0);
        progress(0, size);
    }
    while (done < size) {
        n = size - done < chunk ? size - done : chunk;
        if (!os->unit_read(dev, buf, src + done, n) || !os->unit_write(dev, buf, dst + done, n))
            return -1;
        if (!os->unit_read(dev, chk, dst + done, n))
            return -1;
        for (i = 0; i < n; i++)
            if (buf[i] != chk[i])
                return -1;              /* what was written is not what was read: the old copy stays */
        done += n;
        moved_units += n;
        if (!quiet) {
            for (b = 0; b < BLOCKS; b++)
                mark[b] = 0;
            mark_range(dst, dst + done, 2);
            mark_range(src + done - n, src + done, 1);
            draw_map();
            progress(done, size);
            os->frame();
        }
        if (stop_asked())
            return 0;
    }
    if (!os->volume_sync(dev))
        return -1;                      /* a compressed volume could not store the copy (the card is full) */
    en->start = dst;                    /* the one write that makes the new copy the file */
    os->write_dir(dev);
    if (!os->volume_sync(dev))
        return -1;                      /* not stored: the directory still says what it said */
    moved_files++;
    if (compressed)
        clear_units(src, src + size);   /* the old copy is free space now: give its room on the card back */
    return 1;
}

/* the entry whose data starts at unit u (a file above a gap starts right where the gap ends) */
static int entry_at(int u)
{
    int i;

    for (i = 0; i < sc_n; i++)
        if (SC_ENTRY(sc_idx[i]).start == u)
            return sc_idx[i];
    return -1;
}

/* One step toward gathering the files: 1 a file moved, 0 nothing left to do, -1 stopped (user or failure),
 * -2 stuck (no safe move). */
static int step(void)
{
    int k, h = -1, a, f, best, i, e, r, j;

    scan_files();
    scan_holes();
    for (k = 0; k < sc_holes; k++)
        if (sc_hole_at[k] + sc_hole_len[k] < sc_total) {    /* a gap with a file above it */
            h = k;
            break;
        }
    if (h < 0)
        return 0;
    a = entry_at(sc_hole_at[h] + sc_hole_len[h]);
    if (a < 0)
        return 0;                       /* cannot happen: a file starts where the gap ends */
    if (SC_ENTRY(a).size <= sc_hole_len[h]) {
        r = move_file(a, sc_hole_at[h]);
        return r == 1 ? 1 : -1;
    }
    /* the adjacent file is too big for the gap: the biggest file above that does fit */
    best = -1;
    for (i = 0; i < sc_n; i++) {
        e = sc_idx[i];
        if (SC_ENTRY(e).start > sc_hole_at[h] && SC_ENTRY(e).size <= sc_hole_len[h] &&
            (best < 0 || SC_ENTRY(e).size > SC_ENTRY(best).size))
            best = e;
    }
    if (best >= 0) {
        r = move_file(best, sc_hole_at[h]);
        return r == 1 ? 1 : -1;
    }
    /* none: the adjacent file steps aside into the lowest other gap that holds it */
    f = -1;
    for (j = 0; j < sc_holes; j++)
        if (j != h && sc_hole_len[j] >= SC_ENTRY(a).size) {
            f = j;
            break;
        }
    if (f < 0)
        return -2;
    steps++;
    r = move_file(a, sc_hole_at[f]);
    return r == 1 ? 1 : -1;
}

/* compact(), then on a compressed volume the free space cleared; the result as compact()'s */
static int finish(int r)
{
    if (compressed && (r == 1 || r == -2) && !clear_free() && r == 1)
        r = user_stop ? 0 : -1;
    return r;
}

/* Run it: 1 finished, 0 stopped, -1 a failure, -2 stuck. */
static int compact(void)
{
    int r, guard = 3 * sc_n + 24;

    moved_files = 0;
    moved_units = 0;
    steps = 0;
    user_stop = 0;
    for (;;) {
        r = step();
        if (user_stop)
            return 0;                   /* ESC or Ctrl-C, during a move or while the old copy was cleared */
        if (r != 1) {
            if (r == 0)
                return 1;
            return r == -1 ? (os->breakhit() ? 0 : -1) : r;
        }
        if (!quiet) {
            map_occupancy();
            draw_map();
            scan_files();
            scan_holes();
            draw_stats();
        }
        if (--guard <= 0)
            return -2;
    }
}

static void clear_marks(void)
{
    int b;

    for (b = 0; b < BLOCKS; b++)
        mark[b] = 0;
}

static void usage(void)
{
    printf("Gathers the files of a volume so the free space is one run.\nUsage: DEFRAG [device] [/A] [/Q]\n"
           "  /A  only look      /Q  no screen: do it, print a summary\n");
}

void main(void)
{
    char *t = os->args;
    int pos = 0, i, analyse_only = 0, r, key, before_gaps, before_frag, ok;
    char a[24];

    quiet = 0;
    dev = os->drive();
    while (t[pos] != '\0') {
        if (t[pos] == ' ' || t[pos] == '\t') {
            pos++;
            continue;
        }
        if (t[pos] == '/') {
            i = upch(t[pos + 1]);
            if (i == 'A')
                analyse_only = 1;
            else if (i == 'Q')
                quiet = 1;
            else {
                usage();
                os->set_errorlevel(2);
                return;
            }
            pos += 2;
            continue;
        }
        i = scan_device_arg(t, &pos);
        if (i < 0) {
            usage();
            os->set_errorlevel(2);
            return;
        }
        dev = i;
    }
    if (!os->drive_usable(dev)) {
        os->set_errorlevel(2);
        return;
    }
    if (dev == DOS_DEV_CART || dev == DOS_DEV_BIOS) {
        printf("%s is read-only: its files cannot move.\n", dfs_devname(dev));
        return;
    }
    if (!os->writable(dev)) {
        os->set_errorlevel(2);
        return;
    }
    compressed = os->driver_serving(dev, 2);
    cleared_units = 0;
    scan_open(dev);
    map_geometry();
    if (!sound_volume()) {
        printf("%s has damaged entries (files outside the volume, or on the same units): run CHKDSK first.\n",
               dfs_devname(dev));
        os->set_errorlevel(1);
        return;
    }
    chunk = span / 400;
    if (chunk < 512)
        chunk = 512;
    if (chunk > 8192)
        chunk = 8192;
    buf = os->malloc(chunk);
    chk = os->malloc(chunk);
    if (buf == 0 || chk == 0) {
        if (buf != 0)
            os->free(buf);
        printf("Not enough memory.\n");
        os->set_errorlevel(1);
        return;
    }
    clear_marks();

    if (quiet) {
        scan_files();
        scan_holes();
        before_gaps = sc_holes;
        before_frag = scan_fragmentation();
        if (analyse_only) {
            os->comma_num(sc_free, a);
            printf("%s %d file(s), %s free in %d gap(s), scattered %d%%\n", dfs_devname(dev), sc_n, a, sc_holes,
                   before_frag);
        } else {
            r = finish(compact());
            scan_files();
            scan_holes();
            os->comma_num(moved_units, a);
            printf("%s moved %d file(s), %s %ss; gaps %d -> %d, scattered %d%% -> %d%%\n", dfs_devname(dev),
                   moved_files, a, dfs_unit(dev), before_gaps, sc_holes, before_frag, scan_fragmentation());
            if (compressed) {
                os->comma_num(cleared_units, a);
                printf("%s %ss of old data cleared from the free space (it took room on the card)\n", a, dfs_unit(dev));
            }
            if (r == 0)
                printf("Stopped before it was done; nothing is lost.\n");
            else if (r == -1)
                printf(compressed ? "A move failed (the card has no room for another copy, or it could not be written); "
                       "the files are where they were.\n" :
                       "A move failed (the volume could not be read or written); the files are where they were.\n");
            else if (r == -2)
                printf("No gap is big enough to move the next file safely: free some space and run it again.\n");
            if (r != 1)
                os->set_errorlevel(1);
        }
        os->free(buf);
        os->free(chk);
        return;
    }

    /* the screen */
    draw_frame();
    analyse();
    for (;;) {
        if (analyse_only)
            keys(" Any key: leave");
        else
            keys(" ENTER Defragment   A Analyze again   ESC/Q Quit");
        say(sc_holes > 1 && sc_n > 0 ? "Free space is in several gaps." : "The free space is one run: nothing to do.", 0);
        key = os->getkey();
        if (analyse_only || quit_key(key))
            break;
        if (key == 'a' || key == 'A') {
            analyse();
            continue;
        }
        if (key != DOS_KEY_ENTER && key != 'd' && key != 'D')
            continue;
        keys(" Working...   ESC Stop (the files stay safe)");
        before_gaps = sc_holes;
        before_frag = scan_fragmentation();
        r = finish(compact());
        clear_marks();
        analyse();
        os->comma_num(moved_units, a);
        if (r == 1 && compressed) {
            char c[24];

            os->comma_num(cleared_units, c);
            sprintf(line, "Done: %d file(s) moved, %s %ss copied, %s cleared. Gaps %d -> %d.", moved_files, a,
                    dfs_unit(dev), c, before_gaps, sc_holes);
        } else if (r == 1)
            sprintf(line, "Done: %d file(s) moved, %s %ss copied. Gaps %d -> %d.", moved_files, a, dfs_unit(dev),
                    before_gaps, sc_holes);
        else if (r == 0)
            sprintf(line, "Stopped: %d file(s) moved so far. Nothing is lost.", moved_files);
        else if (r == -2)
            sprintf(line, "Stuck: no gap is big enough to move the next file safely. Free some space and run it again.");
        else
            sprintf(line, "A move failed; the files are where they were.");
        say(line, r == 1 ? INK_GOOD : INK_WRITE);
        keys(" ESC/Q Quit   A Analyze again   ENTER Defragment");
        key = os->getkey();
        if (quit_key(key))
            break;
        if (key == 'a' || key == 'A')
            analyse();
    }
    os->free(buf);
    os->free(chk);
    os->cls();
    (void)ok;
}
