/* ****************************************************************************
 *  chkdsk.c -- CHKDSK: check a volume's directory and say how its free space lies, as a loadable
 *  PROGRAM (C:\DOS\CHKDSK.COM). Needs API version 17.
 *
 *    CHKDSK [device] [/F] [/V]
 *
 *  device  the volume (MEM:, MEM2:, RAM:, DISK: ...), the current drive when left out
 *  /F      fix what can be fixed without losing a file: free the entries that are not usable (a bad
 *          name or size, a file that lies outside the volume, a second entry of the same name) and
 *          make the missing directories that files stand in. Overlapping files are never touched:
 *          it says which, and the files must be copied out (one of the two is damaged).
 *  /V      list every file, with the units it covers
 *
 *  What it checks, from the directory alone (docs/BOOT.md, src/fs.c: a volume holds a header, a
 *  table of DFS_ENTRIES entries and then the files, each one run of units that starts where its
 *  entry says; no table records the free space, it is what no entry covers):
 *    1. the header: the V3DF magic and a version a volume can have;
 *    2. each entry: a path that is made of printable characters and has no empty part, a size that
 *       makes sense, a file that lies inside the data area;
 *    3. names: no two entries alike; every directory a path goes through exists and is a directory;
 *    4. space: no two files cover the same units.
 *  Then the report: files and directories, units used and free, and how the free space is divided
 *  (gaps, the largest, a fragmentation figure; DEFRAG gathers it).
 *
 *  Exit status (IF ERRORLEVEL): 0 when nothing was wrong (or all of it was fixed), 1 when
 *  something is wrong that is still there, 2 for a call that does not make sense.
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"
#include "dfsscan.h"

#define BAD_NAME   1            /* reasons an entry goes (the first one found) */
#define BAD_SIZE   2
#define BAD_RANGE  3
#define BAD_DUP    4

static int fix, verbose;
static int bad[DFS_ENTRIES];    /* 0 or a BAD_* reason */
static int found, repaired;     /* problems still there / put right */

static void problem(char *what, char *path)
{
    found++;
    printf("  %s: %s\n", path, what);
}

/* a path of printable characters, each part not empty, starting with a backslash, not ending with one */
static int name_ok(char *p)
{
    int i, prev = 0;

    if (p[0] != '\\')
        return 0;
    for (i = 0; p[i] != '\0'; i++) {
        if (p[i] < 32 || p[i] > 126)
            return 0;
        if (p[i] == '\\' && prev == '\\')
            return 0;
        prev = p[i];
    }
    return prev != '\\' && i < DOS_MAX_PATH;
}

/* the path of the directory `path` is in, into out; 0 when it is in the root */
static int parent_of(char *path, char *out)
{
    int i, last = 0;

    for (i = 0; path[i] != '\0'; i++)
        if (path[i] == '\\')
            last = i;
    if (last == 0)
        return 0;
    for (i = 0; i < last; i++)
        out[i] = path[i];
    out[i] = '\0';
    return 1;
}

static int free_slot(void)
{
    int i;

    for (i = 0; i < DFS_ENTRIES; i++)
        if (SC_ENTRY(i).path[0] == '\0')
            return i;
    return -1;
}

/* the header: signature words 0..19 are the volume's own text, word 20 the magic, 21 the version */
static void check_header(int dev)
{
    int hdr[24], ver;

    dfs_wread(dev, (char *)hdr, 0, 24);
    if (hdr[20] != DFS_MAGIC) {
        found++;
        printf("  header: the V3DF magic is not there (%d), this is not a V32DFS volume\n", hdr[20]);
        return;
    }
    ver = hdr[21];
    if (ver != DFS_VERSION && ver != DFS_VERSION_BYTE) {
        found++;
        printf("  header: version %d is not one a volume has (1 word, 2 byte addressed)\n", ver);
    }
    if (hdr[0] == 0) {
        found++;
        printf("  header: the signature is empty\n");
    }
}

static void list_file(int i)
{
    struct dfs_entry *e = &SC_ENTRY(i);
    char num[24];

    if (e->size < 0) {
        printf("  %-40s <DIR>\n", e->path);
        return;
    }
    os->comma_num(e->size, num);
    printf("  %-40s %12s  at %d\n", e->path, num, e->start);
}

void main(void)
{
    char *t = os->args;
    char par[DOS_MAX_PATH + 2], cur[DOS_MAX_PATH + 2];
    char num[24], num2[24];
    int dev = os->drive();
    int i, j, pos = 0, ok, p, files = 0, dirs = 0, used = 0, frag, ro;
    struct dfs_entry *e, *f;

    fix = 0;
    verbose = 0;
    found = 0;
    repaired = 0;
    while (t[pos] != '\0') {
        if (t[pos] == ' ' || t[pos] == '\t') {
            pos++;
            continue;
        }
        if (t[pos] == '/') {
            i = upch(t[pos + 1]);
            if (i == 'F')
                fix = 1;
            else if (i == 'V')
                verbose = 1;
            else {
                printf("Unknown switch /%c\nUsage: CHKDSK [device] [/F] [/V]\n", t[pos + 1]);
                os->set_errorlevel(2);
                return;
            }
            pos += 2;
            continue;
        }
        i = scan_device_arg(t, &pos);
        if (i < 0) {
            printf("Not a device: %s\nUsage: CHKDSK [device] [/F] [/V]\n", t + pos);
            os->set_errorlevel(2);
            return;
        }
        dev = i;
    }
    if (!os->drive_usable(dev)) {
        os->set_errorlevel(2);
        return;
    }
    if (dev == DOS_DEV_CART) {
        printf("%s is the install disk inside the cartridge: its files are baked into the ROM, nothing to check.\n",
               dfs_devname(dev));
        return;
    }
    ro = (dev == DOS_DEV_BIOS);
    if (ro && fix) {
        printf("%s is read-only: /F ignored.\n", dfs_devname(dev));
        fix = 0;
    }
    if (!ro && !os->writable(dev) && fix) {
        fix = 0;               /* print_error said why */
    }

    scan_open(dev);
    printf("Checking %s  (%s, %s addressed)\n", dfs_devname(dev), os->volume(dev),
           dfs_unit(dev));   /* the volume's own addressing, not whether a driver is on */
    check_header(dev);

    /* 2 and 3: every entry */
    for (i = 0; i < DFS_ENTRIES; i++) {
        e = &SC_ENTRY(i);
        bad[i] = 0;
        if (e->path[0] == '\0')
            continue;
        if (!name_ok(e->path)) {
            bad[i] = BAD_NAME;
            problem("the name is not a path (not printable, an empty part, or no end)", "(entry)");
            printf("    entry %d, first characters: %c%c%c\n", i, e->path[0] > 32 && e->path[0] < 127 ? e->path[0] : '?',
                   e->path[1] > 32 && e->path[1] < 127 ? e->path[1] : '?', e->path[2] > 32 && e->path[2] < 127 ? e->path[2] : '?');
            continue;
        }
        if (e->size < -1) {
            bad[i] = BAD_SIZE;
            problem("the size is not possible", e->path);
            continue;
        }
        if (e->size > 0 && (e->start < sc_data || e->start > sc_total - e->size)) {
            bad[i] = BAD_RANGE;
            os->comma_num(e->start, num);
            os->comma_num(e->size, num2);
            printf("  %s: lies outside the data area (starts at %s, %s long)\n", e->path, num, num2);
            found++;
            continue;
        }
        for (j = 0; j < i; j++)
            if (SC_ENTRY(j).path[0] != '\0' && !bad[j] && streq(SC_ENTRY(j).path, e->path)) {
                bad[i] = BAD_DUP;
                problem("a second entry with this name", e->path);
                break;
            }
    }

    /* the fixes of the entries (they go before the parents are looked at: a removed directory must
     * be seen as missing) */
    if (fix)
        for (i = 0; i < DFS_ENTRIES; i++)
            if (bad[i]) {
                SC_ENTRY(i).path[0] = '\0';
                SC_ENTRY(i).start = 0;
                SC_ENTRY(i).size = 0;
                bad[i] = 0;
                repaired++;
                found--;
            }

    /* directories every path goes through */
    for (i = 0; i < DFS_ENTRIES; i++) {
        e = &SC_ENTRY(i);
        if (e->path[0] == '\0' || bad[i])
            continue;
        scopy(cur, e->path);
        while (parent_of(cur, par)) {
            p = os->find(dev, par);
            if (p < 0) {
                if (fix && (j = free_slot()) >= 0) {
                    f = &SC_ENTRY(j);
                    scopy(f->path, par);
                    f->start = 0;
                    f->size = -1;
                    repaired++;
                    printf("  %s: the directory was missing; made it\n", par);
                    scopy(cur, par);    /* and its own parent next */
                    continue;
                }
                found++;
                printf("  %s: the directory of %s does not exist\n", par, e->path);
                break;
            }
            if (SC_ENTRY(p).size >= 0)
                problem("is a file, but a path goes through it as a directory", par);
            break;                          /* an existing directory has its own entry to be checked */
        }
    }
    for (i = 0; i < DFS_ENTRIES; i++) {     /* the counts, after the fixes */
        e = &SC_ENTRY(i);
        if (e->path[0] == '\0' || bad[i])
            continue;
        if (e->size < 0)
            dirs++;
        else {
            files++;
            used += e->size;
        }
    }

    /* 4: files on the same units */
    scan_files();
    for (i = 0; i < sc_n; i++)
        for (j = i + 1; j < sc_n; j++) {
            e = &SC_ENTRY(sc_idx[i]);
            f = &SC_ENTRY(sc_idx[j]);
            if (f->start >= e->start + e->size)
                break;                      /* sorted: nothing further overlaps e */
            if (bad[sc_idx[i]] || bad[sc_idx[j]])
                continue;                   /* an entry already named as bad */
            found++;
            printf("  %s and %s overlap, units %d..%d: copy both out\n", e->path, f->path,
                   f->start, (e->start + e->size < f->start + f->size ? e->start + e->size : f->start + f->size) - 1);
        }

    if (fix && repaired > 0)
        os->write_dir(dev);
    if (verbose)
        for (i = 0; i < DFS_ENTRIES; i++)
            if (SC_ENTRY(i).path[0] != '\0')
                list_file(i);

    /* the report */
    scan_holes();
    printf("\n");
    os->comma_num(used, num);
    os->comma_num(os->total_units(dev) - sc_data, num2);
    printf("  %d file(s) and %d director%s in %d of %d entries\n", files, dirs, dirs == 1 ? "y" : "ies",
           files + dirs, DFS_ENTRIES);
    printf("  %s %s(s) in files, of %s usable\n", num, dfs_unit(dev), num2);
    if (!ro) {
        os->comma_num(sc_free, num);
        os->comma_num(sc_largest, num2);
        frag = scan_fragmentation();
        printf("  %s free in %d gap(s), the largest %s: fragmentation %d%%\n", num, sc_holes, num2, frag);
        if (sc_holes > 1 && sc_n > 0)
            printf("  DEFRAG %s gathers the files and joins the free space\n", dfs_devname(dev));
    }
    if (repaired > 0)
        printf("  fixed %d problem(s)\n", repaired);
    if (found == 0) {
        printf("  No problems found.\n");
    } else {
        printf("  %d problem(s) found%s\n", found, fix ? "" : (ro ? "" : ": CHKDSK /F fixes the ones it can"));
        os->set_errorlevel(1);
    }
}
