/* ****************************************************************************
 *  ver.c -- VER: the version and the devices, as a loadable PROGRAM (C:\DOS\VER.COM).
 *  The built-in command in src/cmds.c does the same; this file is the
 *  command as a file, and an example of porting one. See docs/MODULES.md.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    os->puts("\nV32DOS Version ");
    os->puts(os->dos_version);
    os->puts("\nVircon32 Disk Operating System\n");
    os->puts("Keyboard through v32io (v32kbd)\n");
    os->puts("Devices: MEM: (MEM2:-MEM4:) memory card, R: RAM disk, C: cartridge,\n");
    os->puts("D: (DISK:-DISK4:) host disks (V32DEV.SYS),\n");
    if (dfs_state[DOS_DEV_BIOS] == DOS_ST_ABSENT)
        os->puts("B: BIOS ROM disk (needs V32BIOS: not present)\n");
    else
        os->puts("B: BIOS ROM disk (read-only)\n");
}
