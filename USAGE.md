# Using V32DOS

This is the  guide for once `V32DOS` is  built ([BUILD.md](BUILD.md)) and
you want to start it in the emulator  and work with it. It is a tour, not
a  reference: each  section  points  at the  document  that  has all  the
details.

## Contents

  * [What you need](#what-you-need)
  * [Starting it](#starting-it)
  * [First boot and SETUP](#first-boot-and-setup)
  * [The prompt](#the-prompt)
  * [Drives](#drives)
  * [Everyday commands](#everyday-commands)
  * [CONFIG.SYS and AUTOEXEC.BAT](#configsys-and-autoexecbat)
  * [Programs](#programs)
  * [Storage options](#storage-options)
  * [Host disks](#host-disks-disk)
  * [Troubleshooting](#troubleshooting)

## What you need

| | |
|---|---|
| `bin/V32DOS.v32` | the cartridge. Always needed (see "Starting it" for the one exception). |
| `bin/V32BIOS.v32` | the BIOS, optional. With it you get POST, SETUP, a boot menu and the `B:` install disk. |
| a memory card | optional but recommended: it is where your files live between sessions. 256K words (1 MB). |
| a `v32kbd` keyboard | the keyboard device of the v32io project, on one of the four gamepad ports. Port 2 ("Gamepad 3") is the default. |

Without a  `v32kbd` you can  still type with  a gamepad and  an on-screen
keyboard, but BASIC's `INKEY$` needs the real keyboard.

Put  the  BIOS  in  the  emulator's  `Bios`  folder  (`make  bios-install
EMU=/path/to/Emulator` does the  copy), or pick it from the  BIOS menu if
you have the patch in [emulator/](emulator/README.md). Load the cartridge
and insert the memory card from the emulator's own menus.

## Starting it

There are  three ways  to start, and  they differ only  in what  the BIOS
does:

1. **Cartridge with  the stock  BIOS.** Load  `V32DOS.v32` and  power on.
   V32DOS  boots from  the  memory card  if it  holds  a prepared  V32DOS
   volume, else from the cartridge (`CART:`).

2. **Cartridge with  V32BIOS.** The POST  screen counts memory  and lists
   the devices; `DEL` or `Ctrl+S` opens  SETUP, `F8` or `Ctrl+B` the boot
   menu. With  the default  order (CART, MEM,  BIOS, DISK)  the cartridge
   starts  first. Choose  `MEM:` or  `BIOS:` in  the boot  menu to  start
   another way.

3. **V32BIOS alone.** The  full V32BIOS build has a  V32DOS kernel linked
   into its own  ROM. Start it from  the boot menu (`BIOS:`),  or let the
   boot  order  reach it  (SETUP,  Boot  Devices)  when no  cartridge  is
   inserted. That is the install disk:  the same system, with `B:` as the
   boot drive.

Whatever  the route,  V32DOS then  reads `CONFIG.SYS`  and `AUTOEXEC.BAT`
from the root of the boot device and shows the prompt.

> **A card  is not a  complete system on  its own** (yet):  V32DOS itself
> comes from the  cartridge (or from V32BIOS's ROM); the  card holds your
> files and the boot scripts, and  V32BIOS keeps its settings there. Keep
> the V32DOS cartridge inserted.

## First boot and SETUP

With no  prepared card, the  boot device  is `CART:` (or  `BIOS:`), whose
`AUTOEXEC.BAT` ends up running `SETUP  /P`, which asks **Run SETUP now?**
Answer  yes to  install V32DOS  on the  card; answer  no and  you have  a
working prompt on the read-only install disk.

SETUP asks:

1. **How many volumes** (1 to 8) to split the card into.
2. For each volume: its **size** (words, or `64K`, `1M`; ENTER shares what is left equally), **word or byte addressing**, and,
   from volume 2 on, **SpaceSave compression** (2:1 to 6:1). Volume 1 is the boot volume: it cannot be compressed.
3. Which volume gets the commands (`\DOS`). On a two-volume card, choosing the second one leaves `MEM:` as a small boot-only volume
   (the "trampoline", [docs/COMMAND.md](docs/COMMAND.md)).
4. Which of the big programs to copy: `BASIC` (about 176,000 words), `ZM` (43,000) and `ASM` (94,000), each only if it fits.

It  then  **erases   the  card**,  partitions  and   formats  it,  writes
`CONFIG.SYS`  and  `AUTOEXEC.BAT`  on  `MEM:` and  copies  the  commands.
Restart  and V32DOS  boots from  `MEM:`.  The shortcuts:

 * `SETUP /D`  (no questions: one  volume, the commands copied; if they do
   not fit on one word-addressed volume, a small `MEM:` and a byte-addressed
   `MEM2:`)
 * `SETUP /R` (repair a  card without erasing it)
 * `SETUP /R  DRIVE:` repairs any other  volume: a host disk,  `MEM2:`, a
   RAM disk)
 * `SETUP /V`  (reformat one  data volume).  On a  card that  already has
   V32DOS, plain `SETUP` offers Repair, Volume or Erase.

Doing  it by  hand instead  (what  SETUP automates):  `FDISK` to  prepare
`MEM:` (this erases the card), then `COPY C:\AUTOEXEC.BAT MEM:` and `COPY
C:\CONFIG.SYS MEM:`, edit them with `EDIT MEM:\AUTOEXEC.BAT`, restart.

## The prompt

```
    MEM:\>
```

The prompt is  the current drive and directory (`PROMPT` changes it: `PROMPT $N$G`; docs/COMMAND.md). Type  a command and press
ENTER. On the gamepad's on-screen keyboard, R then P, N, B, F, A, E or I does what Up, Down, Left, Right, start, end and Tab do.

| key | does |
|-----|------|
| **Up** / **Down** arrow | the previous / next of the last 32 commands (F3: as Up) |
| **Left** / **Right** arrow | move in the line; typing inserts, **Backspace** / **Delete** delete before / under the cursor |
| **Tab** | complete a command, file or directory name; a second Tab lists the choices |
| **ESC** | clear the line you are typing |
| **Ctrl-C** | stop a running program (BASIC between two lines, `TYPE` at the end of a line); at the prompt it clears the line |
| **F1** / **ESC** in `EDIT` | save / the save-and-quit menu |

Held keys repeat after 24 frames and then every 3 (the v32io keyboard reports only presses and releases, so V32DOS makes the repeats).

`KBD`  shows which  gamepad  port  the keyboard  is  on  and whether  one
answers;  `KBD 0`  .. `KBD  3`  changes it  until the  next restart  (the
built-in default, port 2 / gamepad 3, is `DOS_KBD_PORT` in `V32DOS.c`).

## Drives

| name | alias | what |
|------|-------|------|
| `MEM:` | `M:`, `MEMCARD:` | the memory card; `MEM2:` .. `MEM8:` are its other volumes |
| `RAM:` | `R:` | a RAM disk (128K words), empty at power-off; `RAM1:` .. `RAM7:` on request (`RAMDISK`) |
| `CART:` | `C:` | the install disk inside the cartridge: read-only, with `\DOS` (every command), `\COMMAND.COM`, docs, drivers |
| `BIOS:` | `B:` | the install disk inside V32BIOS (only with V32BIOS): the same plus `\EXAMPLES` and the installer's files |
| `DISK:` | `D:` | host disks (`DISK2:` .. `DISK8:`) once `V32DEV.SYS` is loaded; see below |

Typing a drive name alone switches  to it: `C:`, `RAM:`, `MEM2:`. A path.
can carry a drive: `COPY C:\README.TXT RAM:\` `FDISK` lists every device.
and how big it is; `FREE` shows the room on the current one             .

## Everyday commands

`HELP` lists them; the main ones:

    DIR [path]        list a directory   (DIR /W for names only; DIR *.BAS)
    CD, MD, RD        change, make, remove a directory
    TYPE file         show a text file   (TYPE FILE | MORE for a page at a time)
    EDIT file         the full-screen editor
    COPY a b          copy        COPY *.BAS RAM:       COPY C:\README.TXT MEM:
    MOVE a b          move or rename
    REN old new       rename      REN *.BAS *.BAK
    DEL file          delete (wildcards allowed)
    FORMAT dev        prepare a device: FORMAT MEM2: /B (byte) /W (word) /S4 (compressed 4:1)
    FDISK             devices; P partitions the card; D partitions a host disk; T shows the table
    FREE [dev]  MEM   free space on this drive or the one named;  how the console's RAM is used
    CHKDSK [dev] [/F] check a volume (/F fix what it can, /V list the files)
    DEFRAG [dev]      full-screen map of the volume; ENTER gathers the files so the free space is one run (/A look, /Q no screen)
    FIND "text" file  lines containing text      SORT file      sorted lines
    TREE [path] [/F]  the directory structure (/F with the files)
    FC a b [/B]       compare two files (errorlevel 0 same, 1 different)
    XCOPY a b [/S] [/E] [/Y]  copy a directory tree (/S subdirectories, /E empty ones too, /Y no questions)
    DATE   TIME       show them
    PATH [dirs]       the command search path (default M:\DOS;C:\DOS)
    SET NAME=value    a variable;  SET alone lists them
    VER               the V32DOS version
    EXIT              restart the cartridge

Wildcards `*`  and `?` work  in `DIR`,  `COPY`, `MOVE`, `DEL`  and `REN`.
Output  can  be redirected  (`DIR  >  R:\LIST.TXT`,  `>>` to  append,  `<
file`  for input,  `|  ` between  commands, `>  NUL`  to discard).  Batch
files  (`.BAT`)  support `IF`,  `FOR`,  `GOTO`,  `CALL`, `SHIFT`,  `SET`,
`%1`..`%9`,  `%NAME%`  and `%ERRORLEVEL%`.  All  of  it is  described  in
[docs/COMMAND.md](docs/COMMAND.md).

**Commands are  files.** `DIR C:\DOS`  lists them.  To change one,  put a
file of the same name earlier on the `PATH`:

```
    MD M:\DOS
    COPY C:\DOS\DIR.COM M:\DOS\LS.COM        LS now does what DIR does
    EDIT M:\DOS\LL.BAT                       a batch file as a command
```

## CONFIG.SYS and AUTOEXEC.BAT

Both are plain text,  read from the **root of the  boot device** at every
boot; `CONFIG.SYS` first.

| `CONFIG.SYS` line | does |
|-------------------|------|
| `REM text` | a comment (so is a line starting with `;`) |
| `DEVICE=MEM:` | the default device after boot |
| `DEVICE=BYTEADDR.SYS [/MEM] [/RAM]` | load the byte-addressing driver |
| `DEVICE=SPACESAVE.SYS` | load the compression driver |
| `DEVICE=V32DEV.SYS` | find host disks (`DISK:`) |
| `RAMDISK=256K` or `RAMDISK=RAM2,64K` | size `RAM:`, or make `RAM2:` (size 0 removes it) |
| `PATH=M:\DOS;B:\DOS;C:\DOS` | the search path, set before `AUTOEXEC.BAT` runs |
| `SHELL=file` | a different command interpreter (must begin with `V32COM SHELL`) |
| `BOOT=D:` | carry the boot on to another device, after the `DEVICE=` that makes it |

`AUTOEXEC.BAT` is a batch file that  runs after that; it is where `PATH`,
`SET TEMP=R:\`  (keep pipes off  the card) and  your greeting go.  If the
card's own files are damaged or missing, boot goes on from the cartridge.

## Programs

**EDIT**  `EDIT NOTES.TXT`  —  arrows  move, F1  saves,  ESC opens  the
save/quit menu. Files can be up to 16,384 characters.

**BASIC**  `BASIC GORILLA.BAS`  — a  QBasic-flavoured interpreter  with
text, EGA-style graphics (`SCREEN 9`), `PLAY`/`SOUND` and `INKEY$`. There
is no immediate  mode: write the program with `EDIT`,  run it with `BASIC
file`.  With V32BIOS  the examples  are on  `B:\EXAMPLES\BAS` (`GORILLA`,
`NIBBLES`, `SHAKEOUT`); run  them from there or `COPY` them  to the card.
Ctrl-C stops a program. Reference: [docs/V32BASIC.md](docs/V32BASIC.md).

**ASM**  `ASM HELLO.ASM`  — the  assembler. It  reads an  assembly file
and  writes a  loadable `.COM`  module  (`hello.COM`) that  you then  run
by  name.  Examples:  `B:\EXAMPLES\ASM\HELLO.ASM`,  `examples/HELLO.ASM`.
Details: [docs/MODULES.md](docs/MODULES.md).

**ZM** `ZM C:\GAMES\ZORK1.Z3` — plays  Z-machine version 3 story files.
None is included;  `sh tools/getzork.sh` fetches Zork I  into `games/` on
the build machine,  and `--cart` or `--bios` bakes it  into the cartridge
or the  BIOS (BUILD.md, "Story files").  Or copy any `.Z3`  file onto the
card.

**SYS** installs a boot  image on the card or a host  disk for V32BIOS to
**start

**KEYS**  prints the keys  the keyboard reports

**HELLO**  is the **example module.

`HELP` has one line for each.

## Storage options

* **Word addressing** (the default): one character to a 32-bit word. Simple, and readable without a driver.
* **Byte addressing** (`DEVICE=BYTEADDR.SYS`, then `FORMAT MEM2: /B`): four characters to a word, so four times the room. Each
  volume keeps the addressing it was formatted with. [docs/BYTEADDR.md](docs/BYTEADDR.md)
* **Compression** (`DEVICE=SPACESAVE.SYS`, then `FORMAT MEM2: /S4`): 2:1 to 6:1, for volumes other than the boot volume;
  `SPACESAVE` shows how each is doing. [docs/SPACESAVE.md](docs/SPACESAVE.md)
* **Several volumes** on one card (`FDISK` P, or SETUP). A byte-addressed or compressed card is locked until its driver is loaded,
  but its `CONFIG.SYS` can still be read to find the `DEVICE=` line; keep the drivers on `C:` (the default) or on a word volume.

The memory card has  262,144 words in all; 16,384 of them  at the end are
v32dev's mailbox and are never written by V32DOS.

## Host disks (`DISK:`)

With  the v32io-patched  emulator and  the host  tool `v32dev.py  serve`
(or in v32sim, `--v32dev-host=0=storage:IMAGE`),
files  of your  computer  appear as  drives:  put `DEVICE=V32DEV.SYS`  in
`CONFIG.SYS` (or type `V32DEV`), and `DISK:` .. `DISK8:` can be used like
any drive, partitioned  with `FDISK` D, and even  booted from (`BOOT=D:`;
V32BIOS  can  boot a  `DISK:`  too).  With  no mailbox  nothing  changes.
[docs/V32DEV.md](docs/V32DEV.md)

## Troubleshooting

| you see | it means |
|---------|----------|
| the prompt is `C:\>` or `B:\>` | no prepared card: boot fell back to the install disk. Run `SETUP`. |
| keys do nothing | no `v32kbd` on that port: `KBD` says which; `KBD 0`..`KBD 3` tries another, or use the on-screen keyboard |
| `... is not a V32DOS program` | the `.COM` file is neither a stub nor a module |
| `Bad or missing Command Interpreter` | the `SHELL=` file is wrong; `C:\COMMAND.COM` is used instead |
| `Disk full` while copying | a word-addressed volume is a quarter the size of a byte-addressed one; see `FREE` |
| a volume shows as locked | it is byte-addressed or compressed and its driver is not loaded: check `DEVICE=` in `CONFIG.SYS` |
| `BOOT=D:: not available (is V32DEV running?)` | the host side is not serving; boot carries on from the card |
| a freshly made card boots straight to the cartridge's prompt | `SETUP` has not been run, or `AUTOEXEC.BAT` was not copied to `MEM:` |
| BASIC `INKEY$` returns nothing | needs the `v32kbd` device, not just the on-screen keyboard |
| the BIOS screen says "No bootable device" | none of the devices in the boot order can start: insert the cartridge, or choose `BIOS:` in the boot menu |
