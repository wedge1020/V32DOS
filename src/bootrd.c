/* ****************************************************************************
 *  bootrd.c -- the placeholder for BYTEADDR.SYS. Included by v32dos.c after
 *  fs.c.
 *
 *  BYTEADDR.SYS is a loadable module (mod/byteaddr.c, C:\BYTEADDR.SYS). But
 *  a byte-addressed memory card must be recognized, and its CONFIG.SYS read,
 *  BEFORE any driver can be loaded: it is that CONFIG.SYS that names the
 *  driver. So V32DOS carries a driver entry of its own for the format, the
 *  way a BIOS carries a boot reader: it can read the volume's directory and
 *  its bytes, and nothing else (no write, no format). `present` is 0 until
 *  the real module registers under the same name and takes its place.
 *
 *  The reading code is mod/bya_read.h, a source file shared with the module
 *  (there, dfs_wread and dfs_dir are macros for the API table's members).
 * ****************************************************************************/

#include "mod/bya_read.h"

static struct dos_driver bya_placeholder;
static struct dos_driver ss_placeholder;       /* SPACESAVE.SYS: only its name and format */

static void bya_register_placeholder(void)
{
    bya_placeholder.name = "BYTEADDR.SYS";
    bya_placeholder.command = "BYTEADDR";
    bya_placeholder.unit = "byte";
    bya_placeholder.format = DFS_VERSION_BYTE;
    bya_placeholder.per_word = 4;
    bya_placeholder.data_start = DFS_BDATA_START * 4;
    bya_placeholder.loaded = 0;
    bya_placeholder.present = 0;
    bya_placeholder.read = bya_read;
    bya_placeholder.read_dir = bya_read_dir;
    dos_drivers[dos_driver_count] = &bya_placeholder;
    dos_driver_count++;
    /* A compressed volume cannot be read without its driver at all (the
     * logical volume is inside), so the placeholder holds nothing but the
     * name to ask for: the volume is locked, and can not be the boot device. */
    ss_placeholder.name = "SPACESAVE.SYS";
    ss_placeholder.command = "SPACESAVE";
    ss_placeholder.unit = "word";
    ss_placeholder.format = DFS_VERSION_SPACE;
    ss_placeholder.per_word = 1;
    ss_placeholder.data_start = DFS_DATA_START;
    ss_placeholder.loaded = 0;
    ss_placeholder.present = 0;
    dos_drivers[dos_driver_count] = &ss_placeholder;
    dos_driver_count++;
}

/* A real driver took a placeholder's place in the table: the volumes that
 * were using the placeholder use it now. */
static void dfs_driver_replaced(struct dos_driver *old, struct dos_driver *d)
{
    int i;

    for (i = 0; i < DOS_DEVICES; i++)
        if (dfs_drv[i] == old)
            dfs_drv[i] = d;
}
