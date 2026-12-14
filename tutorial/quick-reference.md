# Quick reference

**Readers:** everyone, once you have read a few chapters and want the answer on one page. Each table ends with the chapter that explains it. Nothing here is new: it is the rest of the series, arranged to look things up. The full lists are `docs/COMMAND.md`, `docs/MODULES.md` and `mod/dosapi.h`.

## Contents

- [Drives and files](#drives-and-files)
- [Commands](#commands)
- [Redirection and pipes](#redirection-and-pipes)
- [Keys](#keys)
- [Batch files](#batch-files)
- [CONFIG.SYS](#configsys)
- [Programming](#programming)
- [Host tools and the build](#host-tools-and-the-build)
- [Messages and what they mean](#messages-and-what-they-mean)

## Drives and files

| name | is | notes |
|---|---|---|
| `M:` `MEM:` | the memory card's first volume | kept between sessions; `MEM2:` to `MEM8:` are the others |
| `R:` `RAM:` | the RAM disk | emptied at power off; `RAM1:` to `RAM7:` made with `RAMDISK` |
| `C:` `CART:` | the install disk in the cartridge | read-only |
| `B:` `BIOS:` | the BIOS ROM disk | read-only; only with V32BIOS |
| `D:` `DISK:` | a host disk | `DISK2:` to `DISK8:` too; needs `V32DEV.SYS` |

A device name typed alone switches to it. A path is `DRIVE:\DIR\NAME.EXT`, at most 63 characters, up to 192 files and directories in a volume. ([Chapter 4](04-the-prompt-drives-and-files.md), [24](24-how-v32dos-works.md))

| extension | is |
|---|---|
| `.COM` | a command: a program module, or a stub that names a built-in |
| `.SYS` | a driver (`DEVICE=` in `CONFIG.SYS`) |
| `.BAT` | a batch file |
| `.BAS` | a BASIC program |
| `.ASM`, `.C` | assembly and C source |
| `.V32O` | an object file from `CC -c` |
| `.Z3` | a Z-machine story |

## Commands

Every command except `CD`, `PATH`, `SET`, `EXIT` and a bare device name is a file in `C:\DOS`. `HELP` (or `?`) lists them; it is longer than a screen, so `HELP | MORE`.

| command | does |
|---|---|
| `CLS` | clear the screen |
| `DIR [path] [/W]` | list a directory; `/W` names only, five to a line |
| `CD [path]` | show or change the directory |
| `MD`, `RD path` | make, remove (empty) a directory (`MKDIR`, `RMDIR`) |
| `TYPE file` | show a text file |
| `EDIT file` | full-screen editor |
| `COPY src dest`, `MOVE src dest`, `REN old new`, `DEL files` (`ERASE`) | files; `*` and `?` allowed in the source |
| `FREE [drive:]` | free space |
| `TREE [path] [/F]` | the directory structure; `/F` also the files |
| `XCOPY src [dest] [/S] [/E] [/Y]` | copy a directory tree; `/S` subdirectories, `/E` also empty ones, `/Y` do not ask before overwriting |
| `MEM` | how RAM is used |
| `CHKDSK [device] [/F] [/V]` | check a volume; `/F` fixes what it can, `/V` lists |
| `DEFRAG [device] [/A] [/Q]` | gather the files so the free space is one run |
| `FORMAT device [/B \| /W] [/S[n]]` | prepare a device; `/B` byte, `/W` word, `/S` SpaceSave |
| `FDISK` | show the devices, partition the card (`P`), prepare a volume |
| `SETUP [/P \| /D \| /R \| /S:dev]` | install V32DOS on the card; `/R` repairs |
| `SYS [target] file` \| `SYS /R` | install or remove a boot image |
| `BYTEADDR [ON [/MEM] [/RAM]]` | show or turn on byte addressing |
| `SPACESAVE [ON]` | compressed volumes (a driver) |
| `RAMDISK [size [name]]` \| `RAMDISK /D name` | make, list or remove RAM disks (`32K`, `1M`, or words) |
| `V32DEV` | look for host disks |
| `DATE`, `TIME`, `VER`, `ECHO text` | as they say |
| `KBD [0-3]` | show or set the keyboard's port |
| `PATH [dirs]`, `SET [NAME=value]`, `EXIT` | the shell's own state; `EXIT` restarts the cartridge |
| `FIND [/V] [/I] [/C] [/N] "text" [files]` | lines that contain a text |
| `SORT [/R] [file]` | sort lines (400 at most) |
| `FC [/B] [/C] [/N] f1 f2` | compare two files; errorlevel 0 same, 1 different, 2 error; `/B` word by word |
| `MORE [file]` | a screen at a time |
| `BASIC file.BAS` | run a BASIC program |
| `ASM file.ASM` | assemble to a `.COM` |
| `CC [options] file.C ...` | compile C (from the cartridge; output to a byte-addressed volume) |
| `V32AS` | the real `v32as`, from the cartridge |
| `ZM story.z3` | play a Z-machine story |

Chapters [4](04-the-prompt-drives-and-files.md), [5](05-working-with-many-files.md), [6](06-redirection-pipes-and-filters.md), [7](07-writing-text-with-edit.md), [13](13-partitions-volumes-and-care.md), [14](14-byte-addressing-and-spacesave.md), [15](15-ram-disks-and-host-disks.md), [16](16-basic-a-first-program.md), [19](19-asm-your-first-command.md), [22](22-cc-compiling-c-on-the-console.md), [23](23-zm-zork-and-the-z-machine.md).

## Redirection and pipes

| write | means |
|---|---|
| `cmd > file` | the output goes to the file (made empty first) |
| `cmd >> file` | appended to it |
| `cmd < file` | the input comes from the file |
| `cmd1 \| cmd2` | cmd1's output is cmd2's input, through `%TEMP%\PIPE0.TMP` (up to four pipes) |
| `cmd > NUL` | the output is thrown away |

`SET TEMP=R:\` keeps pipes off the card. Everything printed follows the redirection, error messages too. ([Chapter 6](06-redirection-pipes-and-filters.md))

## Keys

| key | at the prompt | in `EDIT` |
|---|---|---|
| Up / Down arrow | the previous / next command (the last 32) | move |
| Left / Right arrow | move in the line (typing inserts) | move |
| Tab | complete a command or file name (twice: list them) | |
| Delete | delete under the cursor | delete |
| Backspace | delete a character | delete |
| Enter | run the line | new line |
| Esc | clear the line | the save and quit menu |
| F1 | | save |
| Ctrl-C | clear the line; stops `BASIC`, `TYPE` | |

The key codes a program sees from `os->getkey()`: Up, Down, Left, Right = 1 to 4; Backspace 8, Tab 9, Enter 13; F1 to F12 = 14 to 25; Esc 27; Delete 127; a plain key is its character. ([Chapters 4](04-the-prompt-drives-and-files.md), [7](07-writing-text-with-edit.md), [20](20-asm-files-keys-and-system-calls.md))

## Batch files

| line | meaning |
|---|---|
| `REM text`, `:label` | a comment; a label |
| `@cmd`, `ECHO OFF` / `ON`, `ECHO.` | echo control; a blank line |
| `GOTO label`, `GOTO :EOF` | jump; end the file |
| `CALL name args`, `CALL :label args` | run another file, or a subroutine of this one |
| `SHIFT` | `%2` becomes `%1` |
| `IF [NOT] EXIST file cmd` | |
| `IF [NOT] ERRORLEVEL n cmd` | the last exit status is at least n |
| `IF [/I] [NOT] a==b cmd` | `/I` ignores case |
| `FOR %%v IN (set) DO cmd` | for each item; `%v` at the prompt |
| `FOR /L %%v IN (start,step,end) DO cmd` | for each number |
| `SET NAME=value`, `SET /P NAME=prompt` | a variable (64, names to 31 characters); read a line |
| `PAUSE` | wait for a key |
| `%1` to `%9`, `%0`, `%*` | the arguments |
| `%NAME%`, `%ERRORLEVEL%`, `%PATH%`, `%CD%`, `%%` | variables; a percent sign |

Nesting: 8 deep. ([Chapter 8](08-batch-files.md))

## CONFIG.SYS

| line | does |
|---|---|
| `DEVICE=file.SYS [options]` | load a driver (`BYTEADDR.SYS /MEM /RAM`, `SPACESAVE.SYS`, `V32DEV.SYS`) |
| `DEVICE=MEM:` | make that device the default |
| `SHELL=file` | the command interpreter (default `COMMAND.COM`) |
| `RAMDISK=[name,]size` | make a RAM disk (`RAMDISK=256K`, `RAMDISK=RAM2,64K`) |
| `PATH=dir;dir;...` | the search path (default `M:\DOS;C:\DOS`; `C:\DOS` is always searched last) |
| `BOOT=device` | carry on from another device (the first `BOOT=` counts) |
| `REM text`, `; text` | a comment |

([Chapters 9](09-config-sys.md), [10](10-autoexec-bat-and-the-path.md), [12](12-when-the-boot-goes-wrong.md))

## Programming

**BASIC** ([chapters 16 to 18](16-basic-a-first-program.md)): no immediate mode, no `RUN` or `LIST`; a program is a file. `BASIC file.BAS`. `PRINT` puts a space before a positive number and none after.

**ASM** ([19](19-asm-your-first-command.md), [20](20-asm-files-keys-and-system-calls.md)): the call to a system function:

```text
    isub SP, n              ; room for the arguments
    mov  R2, ...            ; each argument to [SP], [SP+1], ...
    mov  R1, [_os]
    iadd R1, os_NAME        ; the member of the table
    mov  R1, [R1]
    call R1                 ; the result is in R0
    iadd SP, n
```

Registers other than `SP` and `BP` do not survive a call. Compare with `ilt R0, 0` then `jt R0, label`.

**The system calls most used** (`mod/dosapi.h` has all 118):

| call | does |
|---|---|
| `os->puts(s)`, `putc(c)`, `putd(n)`, `cls()` | output |
| `os->getkey()`, `keyhit()`, `getline(buf, max)` | input; `keyhit` never waits (-1 if none) |
| `os->fopen(name, writing)`, `fgetc(h)`, `fputc(h, c)`, `fclose(h)` | files; `fopen` gives a handle or a negative number |
| `os->print_error()`, `set_errorlevel(n)` | report and set the exit status |
| `os->exists(name)`, `fsize(name)`, `malloc(n)`, `free(p)` | sizes in words |
| `os->args`, `os->version` | the arguments string; the API version (data, not functions) |

**C modules** ([21](21-modules-and-the-system-api.md), [22](22-cc-compiling-c-on-the-console.md)): `#include "dosmod.h"`; `void main(void)`; `os` is the first global; no C library unless you `#include <stdio.h>` and friends from `C:\INC` under `CC`.

| `CC` option | does |
|---|---|
| `-o FILE` | name the output |
| `-c` | compile to `.V32O` and stop |
| `-S` | keep the assembly |
| `-I DIR`, `-D NAME[=VAL]` | include directory, macro |
| `-d` | build a driver |
| `-a N` | the API version asked for |
| `-v`, `-k` | timings and memory; keep the temporary files |

## Host tools and the build

| command | does |
|---|---|
| `. tools/env.sh` | put the toolchain on the path (each new shell) |
| `make bootstrap BOOT=archive.tar.gz` | build the toolchain, once |
| `make full` | everything: tools, modules, cartridge, BIOS |
| `make cc` | the `CC` files (after changing `mod/inc/*.h`) |
| `make version V=today` | stamp the version |
| `make clean bios-clean` | start over |
| `v32mod -p\|-d\|-b -o OUT file.c` | build a program, a driver, a boot image |
| `v32mem insert card.memc file '\PATH' [-p N] [-b\|-t]` | put a file on a card; a file with a NUL byte goes in raw |
| `sh tests/run.sh [N ...]`, `-u` | the golden-screen tests; write goldens |
| `sh tools/getzork.sh [--cart\|--bios\|--file PATH\|--remove]` | get Zork I |

([Chapters 27](27-building-and-changing-v32dos.md), [28](28-testing-and-debugging-with-v32sim.md))

## Messages and what they mean

| message | usually |
|---|---|
| `Bad command or file name` | no such command on the `PATH` ([chapter 10](10-autoexec-bat-and-the-path.md)) |
| `File not found` | the name or the directory is wrong |
| `Invalid path`, `Invalid switch`, `No such device` | a typing slip |
| `File already exists` | the name is taken |
| `Disk full` | no gap large enough: a file is one run of words, so try `DEFRAG` |
| `Directory not empty` | `RD` of a directory with files in it |
| `Read-only device` | a write to `C:` or `B:` |
| `File cannot be copied onto itself` | source and destination are the same |
| `... is not a V32DOS program` | a `.COM` that is neither a stub nor a module |
| `... not a V32DOS volume (or byte-addressed or compressed: load the driver)` | the volume needs its driver first ([chapter 14](14-byte-addressing-and-spacesave.md)) |
| `Not enough memory to load ...` | the module is larger than the free heap |
| `Bad or missing Command Interpreter` | `SHELL=` or `COMMAND.COM` is unusable ([chapter 12](12-when-the-boot-goes-wrong.md)) |
| `needs a newer V32DOS` | the module was built for a newer API |
| `[ZM: ... at N]` | a story file that is damaged; insert it again without CR stripping |

---

← [28. Testing and debugging with v32sim](28-testing-and-debugging-with-v32sim.md) · [Index](README.md)
