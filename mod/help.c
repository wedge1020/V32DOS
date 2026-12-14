/* ****************************************************************************
 *  help.c -- HELP: the list of commands, as a loadable PROGRAM (C:\DOS\HELP.COM).
 *  "?" at the prompt runs it too.
 * ****************************************************************************/

#include "dosmod.h"

static char *text[] = {
    "",
    "Available commands:",
    "  CLS     Clear the screen",
    "  DIR     List a directory:  DIR RAM:  DIR \\NOTES  DIR *.TXT  DIR /W",
    "  CD      Show or change directory:  CD \\NOTES",
    "  MD      Create a directory:  MD \\NOTES",
    "  RD      Remove an empty directory",
    "  TYPE    Show a text file:  TYPE README.TXT",
    "  EDIT    Edit a text file:  EDIT MEM:\\NOTES.TXT",
    "  BASIC   Run a BASIC program:  BASIC SNAKE.BAS",
    "  ASM     Assemble a program:  ASM HELLO.ASM  (makes HELLO.COM)",
    "  CC      Compile C, from the cartridge:  CC HELLO.C",
    "  ZM      Play a Z-machine story:  ZM ZORK1.Z3",
    "  COPY    Copy files:  COPY C:\\README.TXT MEM:   COPY *.BAS R:",
    "  MOVE    Move or rename files:  MOVE GORILLA.BAS ..",
    "  DEL     Delete files (wildcards allowed)",
    "  REN     Rename files:  REN old new   REN *.BAS *.BAK",
    "  FREE    Show free space on the current device",
    "  CHKDSK  Check a volume:  CHKDSK MEM: [/F fix] [/V list]",
    "  DEFRAG  Gather the files of a volume, full-screen:  DEFRAG MEM:",
    "  MEM     Show how RAM is used (heap, RAM disks)",
    "  SETUP   Install V32DOS on the memory card (SETUP /S:D: from another device)",
    "  FORMAT  Prepare a device:  FORMAT MEM: [/B or /W] [/S[n]]",
    "  FDISK   Show the devices, partition the card, prepare a volume",
    "  SYS     Install a boot image in the card's boot sector:  SYS file | SYS /R",
    "  BYTEADDR  Byte addressing, 4x the room:  BYTEADDR ON",
    "  V32DEV  Look for host disks (DISK:) on the v32dev mailbox",
    "  SPACESAVE  Compressed volumes (a driver; see FORMAT /S)",
    "  RAMDISK Make or remove RAM disks:  RAMDISK 32K",
    "  DATE    Show the current date",
    "  TIME    Show the current time",
    "  ECHO    Print text",
    "  FIND    Lines that contain a text:  TYPE A.TXT | FIND \"x\"   SORT, MORE: the same way",
    "  SORT    Sort lines:  TYPE A.TXT | SORT",
    "  MORE    Show output a screen at a time:  TYPE A.TXT | MORE",
    "  TREE    Show the directory structure:  TREE [path] [/F lists files too]",
    "  FC      Compare two files:  FC A.TXT B.TXT   FC /B A.COM B.COM (binary)",
    "  XCOPY   Copy a directory tree:  XCOPY \\NOTES R:\\ /S [/E empty dirs] [/Y]",
    "  FOR     FOR %i IN (a b *.TXT) DO TYPE %i      > file, >> file, < file, a | b",
    "  KBD     Show or set the keyboard's gamepad port",
    "  VER     Show the V32DOS version",
    "  PATH    Show or set where commands are looked for",
    "  SET     Show or set variables for batch files:  SET NAME=value",
    "  PROMPT  Change the prompt:  PROMPT $N$G   PROMPT (back to $P$G)",
    "  EXIT    Restart the cartridge",
    "",
    "Each command is a file: DIR C:\\DOS lists them.",
    "",
    "Devices:",
    "  M:   MEM/CARD:   the memory card, kept between sessions",
    "  R:   RAM:        the RAM disk, emptied at power off",
    "  C:   CART:       this install disk (read-only)",
    "  B:   BIOS:       the BIOS ROM disk (read-only; with V32BIOS)",
    "  D:   DISK:       a host disk, DISK2:..DISK8: too (V32DEV.SYS)",
    "A device name typed alone switches devices.",
    "Up/Down: the last commands; Left/Right edit; Tab completes a name.",
    0
};

void main(void)
{
    int i;

    for (i = 0; text[i] != 0; i++) {
        os->puts(text[i]);
        os->putc('\n');
    }
}
