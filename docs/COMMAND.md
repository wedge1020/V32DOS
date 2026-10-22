# COMMAND.COM — commands are files

The V32DOS prompt is a command interpreter, `C:\COMMAND.COM`, and every
command except three is a **file** you can list, copy and replace. `DIR C:\DOS`:

```
HELP.COM   CLS.COM    DIR.COM    MD.COM     MKDIR.COM  RD.COM     RMDIR.COM
TYPE.COM   COPY.COM   DEL.COM    ERASE.COM  REN.COM    EDIT.COM   FREE.COM
FORMAT.COM FDISK.COM  BYTEADDR.COM  DATE.COM  TIME.COM  ECHO.COM  KBD.COM
VER.COM    BASIC.COM
```

Only `CD`, `PATH`, `EXIT` and a bare device name (`M:`) are **internal**: they
change the shell's own state, so they have no file.

## How a line is run

1. An internal command runs.
2. Otherwise the first word is a file. `NAME.COM`, then `NAME.BAT`, is looked
   for in the current directory, then in each directory of `PATH`, and last of
   all in `C:\DOS` (so a `PATH` set to nothing cannot lose every command).
   A word with a path or drive (`M:\TOOLS\ZAP`) is looked for only there; one
   with an extension (`HI.BAT`) only as written.
3. A `.BAT` file runs line by line (nesting is limited to 4).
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
loader, run, and freed ([MODULES.md](MODULES.md)). `C:\DOS\HELLO.COM`, `KEYS.COM`, `ZM.COM` (a Z-machine interpreter) and `ASM.COM` (the assembler, which writes more of them) are examples.
`ECHO VER CLS DATE TIME TYPE MD RD REN FREE DIR COPY DEL` are program files of this kind; the
others are still stubs of the `BUILTIN` kind (the code is in the cartridge, the
file says which of it to run), so a built-in can be turned into a program file
one at a time without changing how the shell finds things.

## PATH

`PATH` shows it, `PATH a;b` (or `PATH=a;b`) sets it, `PATH ;` clears it.
Default: `M:\DOS;C:\DOS`, the memory card first, so a file of yours there wins.

```
MD M:\DOS
COPY C:\DOS\DIR.COM M:\DOS\LS.COM        LS now does what DIR does
EDIT M:\DOS\LL.BAT                       a batch file as a command
```

## Replacing, aliasing, hiding

* A stub that says `V32COM BUILTIN DEL` is `DEL`, whatever it is called:
  `ERASE.COM` is exactly that.
* A file in `M:\DOS` with the name of a command is found first, and
  replaces it. Deleting it brings the cartridge's back.
* Commands on `C:` cannot be deleted; `PATH` can leave them out of the search
  (except for the last-resort `C:\DOS`).

## Startup

After `CONFIG.SYS` is read the shell is found and checked: `SHELL=<file>` if
`CONFIG.SYS` has one, else `COMMAND.COM` in the root of the boot device, else
`C:\COMMAND.COM`. It must begin with `V32COM SHELL`. If a `SHELL=` file is bad,
`Bad or missing Command Interpreter: <file>` is printed and `C:\COMMAND.COM`
is used. Should even that be missing, the built-in commands are called
directly and the prompt still works. Then `AUTOEXEC.BAT` runs: automatically, from the root of
the boot device, if it is there; `CONFIG.SYS` does not name it.

## Compressed volumes

`DEVICE=SPACESAVE.SYS` (or `SPACESAVE ON`) lets V32DOS use compressed volumes of the memory card; `FORMAT MEM2: /S[n]`
makes one (n:1, 2 to 6, default 3; `/S0` makes it plain again). `SPACESAVE` alone shows each compressed volume. The boot
volume cannot be compressed. See [SPACESAVE.md](SPACESAVE.md).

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
a boot image in the memory card's boot sector (`SYS file`, `SYS` to look, `SYS /R` to
remove). `FDISK` gained `P` to partition the card; the devices `MEM2:`..`MEM4:` are
the other volumes. All in [BOOT.md](BOOT.md).

## In the source

| file | what |
|------|------|
| `src/cmdtab.c` (new) | the `C:\DOS` file table; the stub text is generated at boot |
| `src/shell.c` (new) | built-in command table, `PATH`, file search, `.BAT`/`.COM` execution, shell check; `execute_line` moved here |
| `src/fs.c` | `C:` gets `\COMMAND.COM`, the directory `\DOS` and its stubs |
| `src/config.c` | `SHELL=` |
| `src/loader.c` | module loader (see MODULES.md); the shell calls it for program files and `DRIVER` stubs |
| `v32dos.c` | calls `sh_register` and `sh_load_shell`; `run_autoexec` is a short wrapper over `run_batch` |

**Also fixed:** `DIR`/`DEL` with a wildcard behind a path split the argument at the
*first* separator, so `DEL M:\TMP\*.BAK` looked for `\TMP\*.BAK` in the root and
`DIR C:\` failed. It now splits at the last one, as its comment always said.

`DIR C:\DOS` (a named path) also failed with `File not found`: `cmd_dir` joined a
name under the root without its leading backslash (the original had the same
fault: `DIR \README.TXT`). It builds the full path properly now.

## DIR /W, MEM and SETUP

**DIR /W** lists names only, five to a line in 16-character cells; directories
appear as `[NAME]`. `DIR/W` (no space) and `DIR /W C:\DOS` work too.

**MEM** (`C:\DOS\MEM.COM`) shows how the console's 4M words of RAM are used:
program and data, the heap (in use / free / largest block), the stack, and
each RAM disk.

**SETUP** (`C:\DOS\SETUP.COM`) installs V32DOS on the memory card. It asks for
the number of volumes (1-4); for each volume its size (words, `K`, `M`, or
ENTER for an equal share of what is left), word or byte addressing, and, for
volumes 2-4, SpaceSave compression (2:1 to 6:1). The first volume is the boot
volume and cannot be compressed (the kernel has no decompressor, and
CONFIG.SYS must be read from it first). It then loads BYTEADDR.SYS /
SPACESAVE.SYS as needed, partitions and formats the card, writes `CONFIG.SYS`
(with the matching `DEVICE=` lines) and `AUTOEXEC.BAT` on MEM:, and offers to
copy the commands to `MEM:\DOS`. `SETUP /P` first asks "Run SETUP now?"; the
install disks' AUTOEXEC.BAT (C: and B:) use it, so every boot without a
prepared card offers the installer.

SETUP installs from `B:` (the BIOS ROM disk) when it has the install set
(`B:\DOS\DIR.COM`), else from `C:`. `B:` holds SETUP.COM, CONFIG.SYS,
AUTOEXEC.BAT, COMMAND.COM, the drivers and docs at its root and every command of
`C:\DOS` (minus SETUP.COM) in `B:\DOS`. `C:` stays as the baked-in fallback.
