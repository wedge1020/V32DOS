# COMMAND.COM — commands are files

The V32DOS prompt is a command interpreter, `C:\COMMAND.COM`, and every
command except three is a **file** you can list, copy and replace. `DIR C:\DOS`:

```
HELP.COM   CLS.COM    DIR.COM    MD.COM     MKDIR.COM  RD.COM     RMDIR.COM
TYPE.COM   COPY.COM   DEL.COM    ERASE.COM  REN.COM    EDIT.COM   FREE.COM
FORMAT.COM FDISK.COM  BYTEADDR.COM  DATE.COM  TIME.COM  ECHO.COM  KBD.COM
VER.COM    BASIC.COM  MOVE.COM   FIND.COM   SORT.COM   MORE.COM
CHKDSK.COM DEFRAG.COM TREE.COM   FC.COM     XCOPY.COM
```

Only `CD`, `PATH`, `SET`, `PROMPT`, `EXIT` and a bare device name (`M:`) are **internal**: they
change the shell's own state, so they have no file.

## How a line is run

1. An internal command runs.
2. Otherwise the first word is a file. `NAME.COM`, then `NAME.BAT`, is looked
   for in the current directory, then in each directory of `PATH`, and last of
   all in `C:\DOS` (so a `PATH` set to nothing cannot lose every command).
   A word with a path or drive (`M:\TOOLS\ZAP`) is looked for only there; one
   with an extension (`HI.BAT`) only as written.
3. A `.BAT` file runs line by line (see "Batch files" below; nesting is limited to 8).
   A `.COM` file is read for its **first line**:

```
V32COM BUILTIN DIR       run the command built into the cartridge named DIR
V32COM DRIVER BYTEADDR.SYS   run the command of a driver module, loading its file first
V32COM SHELL             this file is a command interpreter (COMMAND.COM)
```

Any other `V32COM` kind prints `program type ... is not supported`; a file
without the `V32COM` word prints `... is not a V32DOS program`.

A `.COM` file that does not begin with a line at all but with the **module
magic** (the bytes `V32M`) is a *program*: real code, read into RAM by the
loader, run, and freed ([MODULES.md](MODULES.md)). `C:\DOS\HELLO.COM`, `KEYS.COM`, `ZM.COM` (a Z-machine interpreter), `ASM.COM` (the assembler, which writes more of them) and `CC.COM` (the C compiler, started by `C:\DOS\CC.BAT`) are examples.
`ECHO VER CLS DATE TIME TYPE MD RD REN FREE DIR COPY DEL MOVE` are program files of this kind; the
others are still stubs of the `BUILTIN` kind (the code is in the cartridge, the
file says which of it to run), so a built-in can be turned into a program file
one at a time without changing how the shell finds things.

## Ctrl-C

**Ctrl-C** stops a program that is running: BASIC between two lines (`BASIC error: Break in line N`), `TYPE` at the
end of a line. At a prompt or an `INPUT` it clears the line, like ESC. (Ctrl-Z is not used: it was DOS's end-of-file
mark, not a break key.) A program that works for a long time asks `os->breakhit()` now and then ([MODULES.md](MODULES.md),
API version 14). While a command prints, the keyboard is read every frame, so what you type ahead waits in the queue
and a key that is released meanwhile does not stay "held".

## PATH

`PATH` shows it, `PATH a;b` (or `PATH=a;b`) sets it, `PATH ;` clears it.
Default: `M:\DOS;C:\DOS`, the memory card first, so a file of yours there wins.
`PATH=a;b` also works in `CONFIG.SYS`, where it is set before `AUTOEXEC.BAT` runs; `PATH=M:\DOS;B:\DOS;C:\DOS` adds the BIOS ROM disk.
A command file on the card is read as it is; one from `C:` is first unpacked from the cartridge (about a tenth of loading BASIC.COM).

```
MD M:\DOS
COPY C:\DOS\DIR.COM M:\DOS\LS.COM        LS now does what DIR does
EDIT M:\DOS\LL.BAT                       a batch file as a command
```

## The prompt: editing, history, completion, PROMPT

The line being typed can be edited anywhere, also past the 80-column wrap (a command is at most 95 characters):

| key | does |
|-----|------|
| Left, Right | move the cursor; what is typed is inserted there |
| Backspace / Delete | delete the character before / under the cursor |
| Up, Down (F3 is Up) | the last 32 commands (16 until 20261213) |
| Tab | complete the word before the cursor (below) |
| ESC, Ctrl-C | clear the line |
| Ctrl-B Ctrl-F, Ctrl-P Ctrl-N, Ctrl-A Ctrl-E, Ctrl-I | on the gamepad's on-screen keyboard (R, then the letter), which has no arrows: left and right, up and down, start and end of the line, Tab |

**Tab** completes the word the cursor is after. The first word of the line (or the first after `|`) is a command: an
internal one, a `.COM` or `.BAT` on the `PATH`, in `C:\DOS` or here (by its name, without the extension), or a directory
here. Any other word, or one with a path in it (`M:\DOC\RE`), is a file or directory name. A unique match is filled in,
with a blank after a file and a `\` after a directory; several matches fill in the part they share, and a second Tab lists
them under the line (up to 64) and draws the prompt again. Names come out the way they are stored: in capitals.

**PROMPT** sets what the prompt shows: `PROMPT $N$G` is `MEM:>`, `PROMPT` alone goes back to `$P$G` (`MEM:\DIR>`).
As in MS-DOS it is just the variable `PROMPT` (`SET PROMPT=...`, `%PROMPT%`, `SET` lists it), so a batch file can change and
restore it. Codes: `$P` device and directory, `$N` device, `$G` `>`, `$L` `<`, `$B` `|`, `$Q` `=`, `$S` blank, `$$` `$`,
`$_` new line, `$T` time, `$D` date, `$V` version, `$A` `&`, `$C` `(`, `$F` `)`, `$H` backspace, `$E` nothing (V32DOS has no
escape sequences). `PROMPT $P$G` in `AUTOEXEC.BAT` is the default spelled out.

## Replacing, aliasing, hiding

* A stub that says `V32COM BUILTIN DEL` is `DEL`, whatever it is called:
  `ERASE.COM` is exactly that.
* A file in `M:\DOS` with the name of a command is found first, and
  replaces it. Deleting it brings the cartridge's back.
* Commands on `C:` cannot be deleted; `PATH` can leave them out of the search
  (except for the last-resort `C:\DOS`).

## Startup

`BOOT=<device>` (after the `DEVICE=` that makes the device, for example `DEVICE=V32DEV.SYS` then `BOOT=D:`) carries the boot on to
that device: it becomes the boot device and current drive and its own `CONFIG.SYS` is run (a `BOOT=` there is ignored); the shell
and `AUTOEXEC.BAT` come from it. If the device isn't ready, `BOOT=` says so and the boot stays where it was.

After `CONFIG.SYS` is read the shell is found and checked: `SHELL=<file>` if
`CONFIG.SYS` has one, else `COMMAND.COM` in the root of the boot device, else
`C:\COMMAND.COM`. It must begin with `V32COM SHELL`. If a `SHELL=` file is bad,
`Bad or missing Command Interpreter: <file>` is printed and `C:\COMMAND.COM`
is used. Should even that be missing, the built-in commands are called
directly and the prompt still works. Then `AUTOEXEC.BAT` runs: automatically, from the root of
the boot device, if it is there; `CONFIG.SYS` does not name it.

## CHKDSK and DEFRAG

A V32DFS volume is a table of 192 directory entries and, after it, the files: each is **one run** of units that starts
where its entry says. Nothing else records which units are free: the free space is whatever no entry covers. So a file is
never "fragmented", but the *free space* is: deleting and rewriting files leaves gaps between the files, and a file wider
than every gap does not fit although the total free space would take it (`FREE` cannot tell you that). Both tools work
from the directory alone.

`CHKDSK [device] [/F] [/V]` checks the header (the `V3DF` magic, a version a volume can have), every entry (a printable path
with no empty part, a size that makes sense, a file inside the data area), the names (no two alike; every directory a path
goes through exists and is a directory) and the space (no two files on the same units), and reports files and directories,
units used and free, the gaps, the largest gap and a **fragmentation** figure (the share of the free space outside the
largest gap). `/V` lists every file with the units it covers. `/F` fixes what can be fixed without losing a file: it frees the
entries that are not usable (a bad name or size, a file outside the volume, a second entry of the same name) and makes the
missing directories files stand in. Overlapping files are never touched: it names them, and they must be copied out. IF
ERRORLEVEL: 0 clean (or all fixed), 1 problems left, 2 a call that makes no sense. `C:` is not checked (its files are in the
ROM), `B:` is checked read-only.

`DEFRAG [device] [/A] [/Q]` gathers the files at the start of the volume so the free space is one run. Without a switch it
is **full screen**: the volume is a map of 78 x 18 blocks, each standing for the same number of units, drawn with the
terminal's shade characters 20, 19, 18 and 17 (a full block, then three lighter ones) by how much of the block files cover,
and blank where it is free. ENTER starts, A looks again, ESC, Q or Ctrl-C leaves (or, while it works, stops: nothing is lost). While it
works the units being read are red and the units being written yellow. `/A` only looks, `/Q` has no screen (it defragments at
once and prints a summary: for batch files and pipes).

It is safe against ESC, Ctrl-C and a power cut: a file is first **copied** into free units, read back and compared, and only then
does its directory entry point there; until that one write the old copy is the file. The usual move is down into the gap
below the file; when the file is too big for it, a smaller file from above takes the gap; when none does, the file steps aside
into another gap and comes back once its old place and the gap are one. If no gap anywhere is as big as the file DEFRAG says so
and stops. The read-only disks have nothing to do.

**Compressed volumes** (`SPACESAVE`). SPACESAVE packs its own storage on the card, but the V32DFS volume inside it is laid out
first fit like any other, so its free space scatters the same way and DEFRAG gathers it. Two things differ. A copy counts as made
only once SPACESAVE has stored it: if the card has no room for a second copy of the next file, the move fails and the old copy stays
the file. And a deleted file's data goes on taking room on the card until its units are written again (a block of zeros takes
none), so DEFRAG writes zeros over every unit a file leaves and, when it is done, over the whole free space: `/Q` says how many units
of old data it cleared, and `SPACESAVE` shows the ratio rise. A file's place in the volume is not where it is on the card, so a
gathered compressed volume does not read faster; what it gains is one free run (a big file fits again) and the room back. Do not run it while a program has files open on the volume. Run CHKDSK first if it says an entry is damaged.

To show it off, scatter a card's files on the host first: `bin/v32frag card.memc` (BUILD.md section 7) moves the files apart without
changing them, and `bin/v32frag --compare card.memc.bak card.memc` afterwards (also after DEFRAG ran) says whether every file is
still the same.

## Hard drive sounds

V32DOS plays a hard drive: a spin-up at power on and a rattle of the heads whenever a volume on the memory card or on a host
disk is read or written (not RAM:, C: or B:). It never waits for the sound: a play is a few register writes, and the SPU does
the rest; a long transfer rattles in step with the video frames instead of making a sound per read. `HDDSOUND=OFF` in
`CONFIG.SYS` turns it off (`HDDSOUND=ON` is the default); a program can ask or set it with `os->hdd_sound(on)` (-1 only asks). Run
from V32BIOS, the BIOS makes the spin-up itself at POST and the *Hard Drive Sounds* setting of SETUP (Sound Settings) decides for
V32DOS too. The sounds are made by `tools/mkhdd.py` (`assets/hdd.wav`, the cart's second `#sound`; the BIOS appends the same cells to its
own sound); `src/hdd.c` plays them on channel 8 and BASIC's SOUND and PLAY use channel 0.

## Compressed volumes

`DEVICE=SPACESAVE.SYS` (or `SPACESAVE ON`) lets V32DOS use compressed volumes of the memory card; `FORMAT MEM2: /S[n]`
makes one (n:1, 2 to 6, default 3; `/S0` makes it plain again). `SPACESAVE` alone shows each compressed volume. The boot
volume cannot be compressed. See [SPACESAVE.md](SPACESAVE.md).

## Host disks (DISK:)

`DEVICE=V32DEV.SYS` (or the `V32DEV` command) turns the block channels of a v32dev mailbox into `DISK:` ... `DISK8:`
(aliases `D:` ... `D8:`): host files that are V32DFS volumes, used like any drive (`DIR D:`, `COPY X D:\`, `FORMAT D:`). When the host stops and serves another image (or the same one again) the
prompt notices and mounts the disk again by itself, saying so. They need the patched emulator (or v32sim) and
`v32dev.py serve`; without them nothing changes. `FDISK` `D` partitions a host disk (up to eight volumes), `FORMAT D: /S` compresses a volume, and `BOOT=D:` in the
card's CONFIG.SYS (after `DEVICE=V32DEV.SYS`) carries the boot on to that partition's CONFIG.SYS, COMMAND.COM and
AUTOEXEC.BAT. See [V32DEV.md](V32DEV.md).

## RAM disks

There are up to eight RAM disks: `RAM:`, made at boot (128K words), and `RAM1:` ... `RAM7:`,
made when wanted. `RAMDISK.COM` (`mod/ramdisk.c`) manages them:

    RAMDISK                 list the RAM disks and their sizes
    RAMDISK 64K             make a new one in the first free name (RAM1: ...)
    RAMDISK 64K RAM3        make RAM3: (or make it again: it comes out empty)
    RAMDISK /D RAM3         take it away and give the memory back

A size is words, or digits and `K` or `M`; 16K to 1M words. `RAM:` can be made again at another
size but not removed; a disk with a file open, or the current drive, cannot be touched.
In `CONFIG.SYS`: `RAMDISK=256K` sizes `RAM:`, `RAMDISK=RAM2,64K` makes `RAM2:` (size 0 removes
a named one). `DEVICE=BYTEADDR.SYS /RAM` makes every RAM disk byte-addressed, those made later
too; `FDISK` lists them all.

## SYS and the partitions

`SYS` is a command with no built-in twin: a program in `C:\DOS\SYS.COM` that installs
a boot image on the memory card or a host disk (`SYS file`, `SYS` to look, `SYS /R` to
remove; `SYS DISK: file` for a host disk): in the boot sector, or in a boot image area when it is too large for that
(`FDISK` P or D, **B** instead of a size). `FDISK` gained `P` to partition the card; the devices `MEM2:`..`MEM8:` are
the other volumes (up to eight). **N** instead of a size makes a *v32nix volume* (partition type 4, for the v32nix operating system):
V32DOS leaves it blank and alone, gives it no drive letter and never formats, checks or defragments it; `T` lists it. All in [BOOT.md](BOOT.md).

## In the source

| file | what |
|------|------|
| `src/cmdtab.c` (new) | the `C:\DOS` file table; the stub text is generated at boot |
| `src/shell.c` (new) | built-in command table, `PATH`, file search, `.BAT`/`.COM` execution, shell check; `execute_line` moved here |
| `src/fs.c` | `C:` gets `\COMMAND.COM`, the directory `\DOS` and its stubs |
| `src/config.c` | `SHELL=` |
| `src/loader.c` | module loader (see MODULES.md); the shell calls it for program files and `DRIVER` stubs |
| `V32DOS.c` | calls `sh_register` and `sh_load_shell`; `run_autoexec` is a short wrapper over `run_batch` |

**Also fixed:** `DIR`/`DEL` with a wildcard behind a path split the argument at the
*first* separator, so `DEL M:\TMP\*.BAK` looked for `\TMP\*.BAK` in the root and
`DIR C:\` failed. It now splits at the last one, as its comment always said.

`DIR C:\DOS` (a named path) also failed with `File not found`: `cmd_dir` joined a
name under the root without its leading backslash (the original had the same
fault: `DIR \README.TXT`). It builds the full path properly now.

## COPY, MOVE and wildcards

`DIR`, `DEL`, `COPY`, `MOVE` and `REN` take the wildcards `*` (any run of characters, also none) and `?` (one
character), in the last part of the name: `DIR *.BAS`, `DEL MEM:\TMP\*.BAK`, `COPY *.BAS R:`,
`COPY *.* MEM3:\BACKUP`, `MOVE A?.TXT ..`. With a pattern, the destination must be a directory or a
device (`R:` is the RAM disk); each file keeps its name and is listed as it is copied. A copy that fails
(a full disk) is removed again and stops the run. `REN *.BAS *.BAK` renames every match: the new name is a pattern
over each old one (`*` keeps the rest of the name or extension, `?` the character at its place: `REN *.TXT N?.DAT`
turns ZETA.TXT into NE.DAT), in the same directory. `DIR` lists directories first, then files, each in name order.

`MOVE source destination` renames within a device (so it is instant, also for a directory) and, to
another device, copies the file and deletes the original once the copy is complete. The destination can
be a directory (`MOVE GORILLA.BAS ..` moves it to the parent, `MOVE X.BAS MEM2:\GAMES`) or a new name.
A directory cannot be moved to another device.

## TREE, FC and XCOPY

`TREE [drive:][path] [/F]` draws the directory structure in the style of MS-DOS `TREE /A` (plain ASCII, so any font shows it);
`/F` lists the files of each directory too. Names come out in order, directories as `+---NAME` (or `\---NAME` for the last one), the
branches of the directories above as `|`:

    MEM:\>TREE A /F
    Folder tree of MEM:\A
    |   F1.TXT
    |
    +---B
    |   |   F2.TXT
    |   |
    |   \---C
    |           F3.TXT
    |
    \---D

A directory with no subdirectories says `No subfolders exist`. Errorlevel 1: the path is not a directory, a wrong switch. Ctrl-C stops it.

`FC [/B] [/C] [/N] file1 file2` compares two files (errorlevel 0 the same, 1 different, 2 a file cannot be read or the line is wrong).
In text mode it shows each group of different lines in the MS-DOS way, the last line that matched, the lines that differ and the next
line that matches, from `file1` and then from `file2`, between `*****` lines. After a difference the files are matched up again at the
nearest place where two lines in a row agree (it looks 50 lines ahead in each; else `Resync failed. Files are too different.`); at most
20 groups are shown. `/C` ignores case, `/N` numbers the lines. `/B` compares word by word, whatever the files hold, and prints
`offset: value1 value2` in hex for each difference (20 at most), and says which file is longer. Both files are read into memory in text
mode (`Out of memory` for one that does not fit: use `/B`).

`XCOPY source [destination] [/S] [/E] [/Y]` copies files and directory trees. The source is a file, a pattern (`*.BAS`) or a directory
(all its files); the destination is a directory (made as the files need it; the current one when left out) or, for one file, a new name.
Without `/S` only the files of the source directory are copied; `/S` also takes the subdirectories (each file is listed as it is copied), `/E`
also makes the empty ones (and implies `/S`). A file that is already there is asked about, `Overwrite NAME (Yes/No/All)?`, unless `/Y`. It copies
through the file system character by character, as `COPY` does, so it goes between word-addressed, byte-addressed and compressed
volumes alike. `XCOPY A A\B /S` is refused (a cyclic copy). Errorlevel 0 copied, 1 no file found, 4 the line or a path is wrong
(also a read-only destination), 5 a file could not be written (the disk is full): the copy stops there. Each of them answers `/?`.

## DIR /W, MEM and SETUP

**DIR /W** lists names only, five to a line in 16-character cells; directories
appear as `[NAME]`. `DIR/W` (no space) and `DIR /W C:\DOS` work too.

**MEM** (`C:\DOS\MEM.COM`) shows how the console's 4M words of RAM are used:
program and data, the heap (in use / free / largest block), the stack, and
each RAM disk.

**SETUP** (`C:\DOS\SETUP.COM`) installs V32DOS on the memory card, in yellow on a
blue screen (the old colours come back when it ends). It asks for
the number of volumes (1-8); for each volume its size (words, `K`, `M`, or
ENTER for an equal share of what is left), word or byte addressing, and, for
volumes 2-8, SpaceSave compression (2:1 to 6:1). The first volume is the boot
volume and cannot be compressed (the kernel has no decompressor, and
CONFIG.SYS must be read from it first). It then loads BYTEADDR.SYS /
SPACESAVE.SYS as needed, partitions and formats the card, writes `CONFIG.SYS`
(with the matching `DEVICE=` lines) and `AUTOEXEC.BAT` on MEM:, and offers to
copy the commands to `MEM:\DOS`. `SETUP /P` first asks "Run SETUP now?"; the
install disks' AUTOEXEC.BAT (C: and B:) use it, so every boot without a
prepared card offers the installer.

| switch | does |
|--------|------|
| `SETUP` | the installer. A card that already has V32DOS first offers **R**epair, **V**olume or **E**rase |
| `SETUP /P` | ask "Run SETUP now?" first |
| `SETUP /D` | the defaults, no questions: one volume the size of the card, word addressing, the commands copied (BASIC, ZM and ASM, each one that fits). On a standard 1 MB card the commands do not fit on one word-addressed volume, so the defaults are two volumes instead: a 16K-word word-addressed `MEM:` that boots, and a byte-addressed `MEM2:` (the rest of the card) with the commands. The same layout is what ENTER gives at "Number of volumes" On a card that already has V32DOS it repairs instead; `/D /F` erases it anyway |
| `SETUP /R` | repair the card, no questions |
| `SETUP /R DISK2:` | the same on any other volume that is ready and can be written: `MEM2:`, `DISK:` .. `DISK8:`, `RAM:` .. `RAM7:` (also `/R:DISK2:`). No memory card is needed unless the volume is on it. The commands go to its `\DOS`; `CONFIG.SYS`, `AUTOEXEC.BAT`, `COMMAND.COM` and the drivers go to the volume that boots (`DISK:` for a host disk, `MEM:` for a card volume, the RAM disk itself). A RAM disk is emptied at power off |
| `SETUP /T:DISK2:` | install on that volume (any volume, as `/R dev`; prepared with FDISK and FORMAT, its drivers loaded): the commands go to its `\DOS`; `DISK:` boots, with a `CONFIG.SYS` (the drivers, `DEVICE=DISK2:`), `AUTOEXEC.BAT` (the PATH), `COMMAND.COM` and the drivers in its root. Nothing is partitioned. With the BIOS booting `DISK:` (docs/BOOT.md of V32BIOS) the machine then runs from the disk. |
| `SETUP /S:D:` | install from that device, not from `B:` or `C:`: it needs the install set -- the commands in `\DOS\*.COM` and, in the root, `COMMAND.COM`, `BYTEADDR.SYS`, `SPACESAVE.SYS`. A host disk (`DISK:`), a RAM disk or another card volume will do. Combine with `/D` or `/R` |
| `SETUP /V` | reformat one data volume (`MEM2:` .. `MEM8:`) with the addressing and compression you pick; `MEM:` and the other volumes are left alone, and `CONFIG.SYS` is rewritten for the drivers the card then needs. A new volume or a different division needs Erase |

**A small boot volume (the "trampoline").** With two or more volumes SETUP asks which one gets the commands.
Choose a later one and `MEM:` stays a small word-addressed volume that only boots: it holds `CONFIG.SYS` and
`AUTOEXEC.BAT` (a 16K-word volume has room to spare for editing them), the drivers load from the built-in `C:`
(`DEVICE=BYTEADDR.SYS`, `DEVICE=SPACESAVE.SYS`), `CONFIG.SYS` ends with `DEVICE=MEM2:` (the volume the system
starts on) and `AUTOEXEC.BAT` begins with `PATH MEM2:\DOS;C:\DOS`. V32DOS itself -- `\DOS` with all its commands
-- lives on the chosen volume, which can be byte-addressed or compressed, so the first volume's limits (word
addressing, never compressed) stop mattering. Repair reads the `DEVICE=` line of `CONFIG.SYS` to find where the
commands are. Example: `MEM:` 16K words, word; `MEM2:` the rest, byte-addressed, 3:1; answer 2.

**Repair** never erases the card. It looks at each volume's header to see which drivers the card needs
(byte-addressed: BYTEADDR.SYS; compressed: SPACESAVE.SYS and BYTEADDR.SYS), loads them if the card is still
locked, copies the commands, drivers and COMMAND.COM again (a file that is already identical is left alone, so a
repair of a healthy card writes nothing), then rewrites `CONFIG.SYS` -- the `DEVICE=` lines the volumes need, every
other line (`RAMDISK=`, `SHELL=`, `REM`) kept -- and writes `AUTOEXEC.BAT` if it is missing (SETUP asks before it
replaces yours). The commands go first so a small file cannot take the hole a big one needs on a full card.

The installer tells what it is about to copy (files and sizes in the volume's own units) and, before it erases
anything, how much the first volume will hold. **BASIC** (about 176,000 words), **ZM** (43,000) and **ASM** (94,000) are
offered one at a time, in that order, each when it fits in what the other commands leave (a byte-addressed volume holds four times as much).
SETUP says which ones do not fit and leaves them out; with `/D` every one that fits goes in; a repair keeps exactly the ones already
on the volume and asks nothing about them. `CC` is never offered (see *ASM and CC*). A command on the card is read as it is, while one from `C:` is unpacked from the cartridge first. A file that
cannot be written because the card is full is removed again and named, rather than left empty.

SETUP's exit status is 0 when it installed or repaired something and 1 otherwise (`IF ERRORLEVEL 1` in a batch file).

SETUP installs from `B:` (the BIOS ROM disk) when it has the install set
(`B:\DOS\DIR.COM`), else from `C:`, or from the device `/S:` names. `B:` holds SETUP.COM, CONFIG.SYS,
AUTOEXEC.BAT, COMMAND.COM, the drivers and docs at its root and every command of
`C:\DOS` (minus SETUP.COM) in `B:\DOS`. `C:` stays as the baked-in fallback.

## Batch files

A `.BAT` file is run by the shell line by line: each line is expanded, echoed (unless `ECHO OFF` or the line starts
with `@`), and run as if typed. A batch file may call another, up to 8 deep (`CALL name args` is the same as `name args`;
control always returns to the caller).

| line | meaning |
|------|---------|
| `REM text` | a comment |
| `:label` | a label for GOTO and CALL (also `::`); not echoed |
| `GOTO label`, `GOTO :EOF` | continue at the label (the file is read again from the top; ESC stops a loop that jumps back), or end the file |
| `CALL :label args` | run the file from that label on, as a subroutine with its own `%1`..`%9`; `GOTO :EOF` (or the end of the file) returns to the line after the `CALL`. Variables are shared. Each call uses one of the 8 nesting levels |
| `SHIFT` | `%2` becomes `%1`, and so on (`%*` is what is left) |
| `IF [NOT] EXIST file cmd` | run `cmd` if the file is there |
| `IF [NOT] ERRORLEVEL n cmd` | run `cmd` if the last command's exit status is at least n |
| `IF [NOT] a==b cmd` | run `cmd` if the two words are equal (case matters): `IF "%1"=="" GOTO usage` |
| `IF /I [NOT] a==b cmd` | the same, ignoring case (`IF /I "%1"=="GO" ...`); `/I` and `NOT` may come in either order |
| `FOR /L %%v IN (start,step,end) DO cmd` | run `cmd` for the numbers start, start+step ... up to end (down to it when the step is negative; a step of 0 is an error; at most 100,000 times; Ctrl-C stops it): `FOR /L %%i IN (1,1,5) DO ECHO %%i` |
| `FOR %%v IN (set) DO cmd` | run `cmd` once for each item of the set, `%%v` replaced by it (`%v` at the prompt). Items are separated by blanks, commas or semicolons; an item with `*` or `?` is the files that match (up to 32, in directory order, with the directory part as written): `FOR %%f IN (*.TXT M:\DOC\*.BAK) DO TYPE %%f` |
| `PAUSE` | "Press any key to continue . . ." |
| `ECHO OFF`, `ECHO ON`, `@cmd` | echo of the lines; `ECHO.` prints a blank line (ON again when the outermost file ends) |
| `SET NAME=value` | a variable (64 at most, names to 31 characters, upper-cased -- 16 and 11 until 20261213; `SET NAME=` removes it); `SET` lists them; `SET /P NAME=prompt` reads a line into one |
| `%1`..`%9`, `%0`, `%*` | the arguments, the file's name, all the arguments |
| `%NAME%`, `%%` | a variable; a percent sign. `%ERRORLEVEL%` is the last command's exit status (`%PATH%` the search path, `%CD%` the current directory as the prompt shows it: `MEM:\DIR`) |

`IF` can be nested (`IF EXIST X IF NOT "%1"=="" GOTO go`), and its command may be a `FOR` or the reverse. Variables and
parameters are expanded before the line is looked at, so `%1` can hold a command. Typed at the prompt, a line has its
`%NAME%`, `%ERRORLEVEL%` and `%%` expanded too, and `FOR` works there (`FOR %i IN (A B) DO ECHO %i`); `GOTO`, `CALL`,
`IF`, `SHIFT` and `PAUSE` are for batch files and say so.

**Exit status.** Before each command V32DOS clears the status (except before `ECHO`, `SET` and `PATH`, so that
`ECHO %ERRORLEVEL%` shows it); a command that prints an error through the system (`print_error`: File not found, Disk
full...) sets it to 1, an unknown command sets 1, and a program module can set it itself with `os->set_errorlevel(n)`
(API 9). `IF ERRORLEVEL 1` after `COPY` therefore tells whether the copy failed. `DIR` sets it to 1 when it finds
nothing, `FIND` when no line matched (2 for a bad call). SETUP sets it too.

## Redirection and pipes

    cmd > file        the output goes to the file (made empty first)
    cmd >> file       ...appended to it
    cmd < file        the input comes from the file
    cmd1 | cmd2       cmd1's output is cmd2's input
    cmd > NUL         the output is thrown away

Words in "quotes" are left alone (`ECHO "a>b"`). Everything that is printed follows the redirection: the built-in
commands, programs (`os->puts`/`putc`), error messages too. A pipe is run in two steps: `cmd1` writes
`%TEMP%\PIPE0.TMP` (the current directory when `TEMP` is not set -- `SET TEMP=R:\` keeps the card from being written),
then `cmd2` reads it and the file is deleted; the two never run at the same time. Up to four pipes in a line.
Key repeat: the v32io keyboard reports only presses and releases (a USB keyboard does not repeat by itself either), so V32DOS makes the repeats: a held key is typed again after 24 frames, then every 3 frames (`DOS_KBD_DELAY`, `DOS_KBD_RATE` in src/io.c); modifiers do not repeat. `tests/session05.txt` holds a key with `@hold KEY FRAMES`.

The keyboard is what a program reads when nothing is redirected. A program reading redirected input with
`os->getline` gets -1 at the end of the input (API 12: `os->stdin_redirected()` tells it the input is a file;
`os->output_is_screen()` and `os->getkey_tty()` are for a program that must still talk to the person, as MORE does).
In a `FOR` the redirection belongs to the command inside it (so `FOR %%i IN (A B) DO ECHO %%i >> OUT.TXT` appends twice).

The filters are programs: `FIND [/V] [/I] [/C] [/N] "text" [file ...]` (lines that contain a text, in one file, in several (each under a line `---------- NAME`; with `/C` `---------- NAME: count`; wildcards: `FOR %f IN (*.TXT) DO FIND "x" %f`) or in the input; `/V` the others, `/I`
ignoring case, `/C` only counting, `/N` numbering), `SORT [/R] [file]` (the lines in order, to 400 of them) and
`MORE [file]` (a screenful at a time when the output is the screen; ESC stops). `TYPE FILE | FIND "x"`,
`FIND "x" < FILE` and `DIR | SORT` do what they say.

## ASM and CC: programs that make programs

`ASM [-p|-d|-c|-b] [-o FILE] [-a N] [-l] FILE.ASM [MORE.ASM ...]` assembles Vircon32 assembly; by default it writes a `.COM` program module
in the current directory ([MODULES.md](MODULES.md)). It reads hand-written assembly and also what the C compiler writes (`.local` labels,
`label+N`, `%ifdef`, `datasym`; [ASM-NOTES.md](ASM-NOTES.md)). Any failure sets the errorlevel to 1 and writes nothing; success sets 0.

`CC [-o FILE] [-c] [-S] [-I DIR] [-D NAME[=VAL]] [-d] [-a N] [-v] [-k] FILE.C [FILE.C|FILE.V32O ...]` compiles C on the console and writes the program.
`CC -c` compiles each source to an object (`FILE.V32O`) and stops; objects named with the sources are linked in.
`V32AS [options] FILE.ASM ...` is the host assembler `v32as` itself (every option: `-b -c -g -r FILE --symbols FILE -E` ...), see [ASM-NOTES.md](ASM-NOTES.md).

| option | does |
|--------|------|
| `-o FILE` | the output; by default the first source's name with `.COM` (`.SYS` with `-d`), in the source's directory |
| `-c` | compile each source to `FILE.V32O` next to it and stop (no link, no ASM); `.V32O` objects and `.V32A` archives among the sources are linked in, in the order given |
| `-S` | also keep the assembly, `FILE.ASM` next to the output (otherwise it is a temporary, `_CCTMP.ASM`, and is deleted) |
| `-I DIR` | add a directory to the include path (repeatable) |
| `-D NAME[=VAL]` | define a macro (repeatable) |
| `-d` | build a driver module (`.SYS`) instead of a program |
| `-a N` | the API version the module asks for (handed to ASM) |
| `-v` | name the stages, with their time (frames) and the heap used |
| `-k` | keep the temporaries |

The include path is the directory of the file that includes (for `"x.h"`), then each `-I`, then the first source's directory, then `C:\INC`
(`DOSMOD.H`, `DOSAPI.H`, the C library headers `STDIO.H STRING.H CTYPE.H STDLIB.H ASSERT.H`, and the compiler's `STDARG.H STDDEF.H LIMITS.H STDBOOL.H STDINT.H`). Several sources are linked into one program. The language is module-style C: `#include "dosmod.h"`, everything through the `os` table (`os->puts`, `os->malloc` ...);
the headers add `printf`, `snprintf`, `fopen`, `strlen`, `malloc`, `qsort` ... as header-only code (docs/CC.md, "The C library for CC programs"). Not supported: the hosted ISO library (`libc.v32a`) and hosted programs. CC compiles with v32cc itself and runs `ASM -p` on the result.

```
M:\>COPY C:\CC\HELLO.C MEM:
M:\>CC HELLO.C
HELLO.COM written
M:\>HELLO
```

On a compile error v32cc's messages are printed, nothing is written (an existing `HELLO.COM` stays as it was) and the errorlevel is 1; on
success it prints `FILE.COM written` and the errorlevel is 0. `C:\CC` also holds `VER.C`, `CLS.C`, `TABLES.C` and `API.C`.

`CC.COM` is 855,024 bytes (192,529 image words): it lives in `C:\CC\CC.COM`, and `C:\DOS\CC.BAT` (`@C:\CC\CC.COM %*`) starts it, so that
`COPY C:\DOS\*.COM` and SETUP go on working. It does not fit a word-addressed volume: copying it to a card needs a byte-addressed or SPACESAVE
volume. SETUP does not install it, and V32BIOS's `B:` volume does not have it (it does not fit the BIOS ROM window). Measured on V32DOS
(60 frames a second): loading `CC.COM` from the cartridge takes 173 frames (2.9 s); `CC CLS.C` takes 4.6 s in all, `CC HELLO.C` 4.8 s and
`CC DIR.C` (305 lines) 6.6 s; the heap high-water mark is 189 K words for HELLO and 467 K for DIR. See [CC.md](CC.md).

## Zork and other story files

`ZM.COM` plays Z-machine (version 3) story files, but none comes with V32DOS: they are not ours to distribute.
`tools/getzork.sh` fetches the Zork I story file from its public repository (github.com/historicalsource/zork1,
`COMPILED/zork1.z3`) onto your machine, checks that it is a version 3 story file with a matching length (and its
SHA-256 if you give one: `ZORK1_SHA256=...` or a line in `games/ZORK1.SHA256`), and keeps it as `games/ZORK1.Z3`.

| | |
|---|---|
| `sh tools/getzork.sh --cart` | also bakes it into the cartridge (`make games`, then `make`): `C:\GAMES\ZORK1.Z3`, about 109,000 words of ROM |
| `sh tools/getzork.sh --bios` | also stages it for V32BIOS's ROM disk (`bios/romvol-extra/GAMES`, then rebuild the BIOS): `B:\GAMES\ZORK1.Z3` |
| `sh tools/getzork.sh --file PATH` | use a copy you already have instead of downloading |
| `sh tools/getzork.sh --remove` | take it out of both again (`make games-clean`) |

Play it with `ZM C:\GAMES\ZORK1.Z3` (or `B:\GAMES\ZORK1.Z3`); `COPY` it to the card to keep it there. Without the
script nothing changes: `mod/gamefiles.h` is the empty one, and no `\GAMES` directory exists. A cartridge or BIOS
built with the story in it is for your own use; do not hand it on. The kernel inside V32BIOS never carries a story of
its own: B: does.
