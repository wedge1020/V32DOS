# 4. The prompt, drives and files

**Readers:** everyone. This is the chapter where a newcomer learns to *use* the system; all later chapters assume it. Programmers and students: the notes on [volumes](#mem-and-mem2-are-different-places) and on [commands as files](#where-commands-come-from) matter later. Advanced users: skim to the [error messages](#when-something-goes-wrong).

Every screen here comes from the system installed in [chapter 3](03-first-boot-and-setup.md), with `MEM:` a small boot volume and `MEM2:` the large byte-addressed one. A line that starts with a prompt such as `MEM2:\>` is what **you type** after the `>`. The rest is the system's answer.

## Contents

- [Reading the prompt](#reading-the-prompt)
- [Asking the system about itself](#asking-the-system-about-itself)
- [Help](#help)
- [Listing files](#listing-files)
- [Your first file](#your-first-file)
- [Directories](#directories)
- [Copying, renaming, deleting](#copying-renaming-deleting)
- [Drives](#drives)
- [MEM: and MEM2: are different places](#mem-and-mem2-are-different-places)
- [Where commands come from](#where-commands-come-from)
- [When something goes wrong](#when-something-goes-wrong)
- [Summary of commands](#summary-of-commands)
- [Try it](#try-it)

## Reading the prompt

```text
MEM2:\>
```

The prompt says *where you are*: the **drive** (`MEM2:`), then a backslash `\` that stands for the **root** (the top directory of the drive), then `>`, where your typing goes. After you enter a directory the path grows (`MEM2:\NOTES>`). Whatever you type is run when you press ENTER; case does not matter (`dir`, `DIR`, `Dir` are the same).

A few editing keys, to start with: **Up arrow** brings back the last line you typed (press it again for older ones, **Down** to come back), **Left** and **Right** move in the line so you can fix a typo where it is, **Tab** finishes a command or file name for you (`TY` Tab gives `TYPE`; press it twice when several names fit to see them), and **ESC** clears the line you are typing. On the gamepad's on-screen keyboard, which has no arrows, **R** then **P**, **N**, **B**, **F** or **I** does the same.

## Asking the system about itself

```text
MEM2:\>ver

V32DOS Version 20261206-dev
Vircon32 Disk Operating System
Keyboard through v32io (v32kbd)
Devices: MEM: (MEM2:-MEM8:) memory card, R: RAM disk, C: cartridge,
D: (DISK:-DISK8:) host disks (V32DEV.SYS),
B: BIOS ROM disk (needs V32BIOS: not present)
```

`VER` says which version you have and which devices the system knows. The date and time:

```text
MEM2:\>date
Current date is 01-01-2026
MEM2:\>time
Current time is 00:00:11
```

The Vircon32 has no battery clock, so these start from a fixed value at every power on. (`DATE` and `TIME` can set them: chapter 10.)

Two commands report on space. `FREE` is about the disk you are on, or the one you name (`FREE RAM:`):

```text
MEM2:\>free
    392,333 bytes free on MEM2:
    of 886,848 bytes usable
    494,515 bytes in 38 file(s)
```

and `MEM` is about the machine's memory, in words:

```text
MEM2:\>mem

Memory                            Words
---------------------------------------
Total RAM                     4,194,304
Program and data              1,048,576  (below the heap)
Heap                          2,883,584
  in use                        135,889
  free                        2,747,671
  allocatable at once         2,738,705
Stack                           262,144

RAM disks (taken from the heap)
  RAM:                          131,072  510,368 bytes free
```

> [!NOTE]
> **Students:** `FREE` counts **bytes** and `MEM` counts **words**, because the first describes a byte-addressed volume and the second the console's real memory. The numbers tell you something: the RAM disk is made of 131,072 words, which is 524,288 bytes at four to a word; `FREE` shows 510,368 of them as free for files, and the rest is its own bookkeeping.

## Help

```text
MEM2:\>help
```

lists every command with one line of use, the devices, and a reminder: *"Each command is a file: `DIR C:\DOS` lists them."* The end of the listing looks like this:

```text
  KBD     Show or set the keyboard's gamepad port
  VER     Show the V32DOS version
  PATH    Show or set where commands are looked for
  SET     Show or set variables for batch files:  SET NAME=value
  PROMPT  Change the prompt:  PROMPT $N$G   PROMPT (back to $P$G)
  EXIT    Restart the cartridge

Each command is a file: DIR C:\DOS lists them.

Devices:
  M:   MEM/CARD:   the memory card, kept between sessions
  R:   RAM:        the RAM disk, emptied at power off
  C:   CART:       this install disk (read-only)
  B:   BIOS:       the BIOS ROM disk (read-only; with V32BIOS)
  D:   DISK:       a host disk, DISK2:..DISK8: too (V32DEV.SYS)
A device name typed alone switches devices.
Up/Down: the last commands; Left/Right edit; Tab completes a name.
```

It is longer than a screen; the first part scrolls past. `HELP | MORE` shows it a page at a time ([chapter 7](README.md#reading-order)).

## Listing files

`DIR` lists a directory. On a fresh system:

```text
MEM2:\>dir

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\

.                   <DIR>
..                  <DIR>
DOS                 <DIR>

     0 file(s) 0 bytes
     3 dir(s)
     392,333 bytes free
```

Each line is an entry: a name, and either `<DIR>` (a directory) or a size. The entries `.` ("this directory") and `..` ("the one above") are in every directory. The sizes are in **bytes** on this volume; on a word-addressed one they say `words`, as on the cartridge disk below.

`DIR /W` prints names only, in columns, with directories in brackets:

```text
MEM2:\>dir mem2:\dos /w

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\DOS

[.]             [..]            ASM.COM         BASIC.COM       BYTEADDR.COM
CHKDSK.COM      CLS.COM         COPY.COM        DATE.COM        DEFRAG.COM
DEL.COM         DIR.COM         ECHO.COM        EDIT.COM        ERASE.COM
FDISK.COM       FIND.COM        FORMAT.COM      FREE.COM        HELLO.COM
HELP.COM        KBD.COM         KEYS.COM        MD.COM          MEM.COM
MKDIR.COM       MORE.COM        MOVE.COM        RAMDISK.COM     RD.COM
REN.COM         RMDIR.COM       SORT.COM        SPACESAVE.COM   SYS.COM
TIME.COM        TYPE.COM        V32DEV.COM      VER.COM         ZM.COM

     38 file(s) 494,515 bytes
     2 dir(s)
     392,333 bytes free
```

A directory may be named with a drive: `dir mem2:\dos` works from anywhere.

## Your first file

`ECHO` prints its text. The `>` after a command is **redirection**: it sends the output to a file instead of the screen, creating it:

```text
MEM2:\>echo Hello, V32DOS! > hello.txt
MEM2:\>type hello.txt
Hello, V32DOS!
MEM2:\>dir

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\

.                   <DIR>
..                  <DIR>
DOS                 <DIR>
HELLO.TXT                  15 bytes

     1 file(s) 15 bytes
     3 dir(s)
     392,318 bytes free
```

`TYPE` prints a file. The file is 15 bytes: the 14 characters of `Hello, V32DOS!`, and a line end. Names are shown in capitals; you may type them in any case.

For longer text you want an editor: `EDIT`, [chapter 6](README.md#reading-order).

## Directories

A **directory** groups files, like a folder. `MD` (make directory) creates one and `CD` (change directory) moves into it:

```text
MEM2:\>md notes
MEM2:\>copy hello.txt notes
    15 byte(s) copied
MEM2:\>cd notes
MEM2:\NOTES>dir

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\NOTES

.                   <DIR>
..                  <DIR>
HELLO.TXT                  15 bytes

     1 file(s) 15 bytes
     2 dir(s)
     392,303 bytes free
```

The prompt changed to `MEM2:\NOTES>`: that is the **current directory**. Names without a directory are looked up *there*. To go up one level: `cd ..`. `CD` on its own says where you are:

```text
MEM2:\NOTES>cd ..
MEM2:\>cd
MEM2:\
```

(The free space shrank by 15 bytes for the copy, and 15 more for the directory entry, then no more: `392,318` became `392,303`. Directories are cheap.)

## Copying, renaming, deleting

```text
MEM2:\NOTES>ren hello.txt greeting.txt
MEM2:\NOTES>cd ..
MEM2:\>del hello.txt
```

`COPY from to` copies, `REN old new` renames, `DEL name` deletes a file, `MOVE` moves it, `RD` removes an *empty* directory:

```text
MEM2:\>rd notes
Directory not empty
```

The system refuses: `NOTES` still holds `GREETING.TXT`. Delete the file first, then the directory. (There is no undelete. `DEL` is final.)

`*` and `?` in a name match many files (`DEL *.TXT`); [chapter 7](README.md#reading-order) has the rules.

## Drives

A drive name followed by a colon, typed alone, **switches to it**:

```text
MEM2:\>ram:
RAM:\>dir

 Volume in RAM: is V32DOS RAM DISK
 Directory of RAM:\

.                   <DIR>
..                  <DIR>

     0 file(s) 0 bytes
     2 dir(s)
     510,368 bytes free
RAM:\>c:
CART:\>dir \

 Volume in CART: is V32DOS INSTALL DISK
 Directory of CART:\

.                   <DIR>
..                  <DIR>
CC                  <DIR>
DOS                 <DIR>
INC                 <DIR>
AUTOEXEC.BAT              120 words
BYTEADDR.SYS            9,688 words
BYTEADDR.TXT            1,861 words
COMMAND.COM                13 words
CONFIG.SYS                897 words
HELP.TXT                1,404 words
README.TXT              1,795 words
SPACESAVE.SYS          26,280 words
V32DEV.SYS             22,724 words

     9 file(s) 64,782 words
     5 dir(s)
     0 words free
```

`RAM:` is the RAM disk: empty, and lost at power off, so it is the place for scratch files. `C:` (also called `CART:`) is the read-only install disk, shown to be "0 words free" because you cannot add to it. Note its sizes are in *words*: it is word addressed.

Each drive remembers the directory you were in, so `ram:` returns to wherever you left it.

## MEM: and MEM2: are different places

This catches everyone once. With the layout of chapter 3 there are two volumes of the memory card, and they are separate disks:

```text
CART:\>mem:
MEM:\>dir

 Volume in MEM: is V32DOS DISK V1
 Directory of MEM:\

.                   <DIR>
..                  <DIR>
AUTOEXEC.BAT              118 words
CONFIG.SYS                 77 words

     2 file(s) 195 words
     3,685 words free
```

`MEM:` is the small boot volume, holding only the two start-up files and 3,685 words free. Everything we made is on `MEM2:`:

```text
MEM:\>cd \notes
File not found
MEM:\>del \notes\greeting.txt
File not found
```

and `\notes` does not exist on `MEM:`, so these fail, as does copying `mem:\notes\greeting.txt` to the RAM disk from the same mistake:

```text
RAM:\>copy mem:\notes\greeting.txt ram:
File not found
```

The file is at `mem2:\notes\greeting.txt`. When a file is "not found" and you are sure it exists, look at the drive in the prompt first.

> [!NOTE]
> **System builders:** `MEM:` is *the* volume that boots. With a single volume it also holds everything else; the two-volume layout trades a little complexity for four times the room. Chapter 8 covers `FDISK`, `FORMAT` and how to change the layout later.

## Where commands come from

You type `dir`; something runs. What? The shell does not have `DIR` inside it. It looks for a file named `DIR.COM` (or `DIR.BAT`) in the **current directory** and then in each directory of the **search path**:

```text
MEM2:\>path
PATH=MEM2:\DOS;C:\DOS
```

So `dir` was found as `MEM2:\DOS\DIR.COM`. If it were not there, `C:\DOS\DIR.COM` would be next. That is why the system works even on a card that has none of the commands installed, and why the cartridge's list is longer than the card's:

```text
CART:\>dir /w \dos

 Volume in CART: is V32DOS INSTALL DISK
 Directory of CART:\DOS

[.]             [..]            ASM.COM         BASIC.COM       BOOTDEMO.SYS
BYTEADDR.COM    CC.BAT          CHKDSK.COM      CLS.COM         COPY.COM
DATE.COM        DEFRAG.COM      DEL.COM         DIR.COM         ECHO.COM
EDIT.COM        ERASE.COM       FDISK.COM       FIND.COM        FORMAT.COM
FREE.COM        HELLO.COM       HELP.COM        KBD.COM         KEYS.COM
MD.COM          MEM.COM         MKDIR.COM       MORE.COM        MOVE.COM
RAMDISK.COM     RD.COM          REN.COM         RMDIR.COM       SETUP.COM
SORT.COM        SPACESAVE.COM   SYS.COM         TIME.COM        TYPE.COM
V32AS.BAT       V32DEV.COM      VER.COM         ZM.COM

     42 file(s) 567,768 words
     2 dir(s)
     0 words free
```

The cartridge also carries things SETUP does not copy (`SETUP.COM`, `CC.BAT`, `V32AS.BAT`, `BOOTDEMO.SYS`); they run from `C:\DOS` through the path.

`SET` shows variables for batch files; there are none yet:

```text
MEM2:\>set
MEM2:\>
```

**You can see the cost of a command.** A small command is a few words of code; the biggest (`BASIC`, `ASM`) are why SETUP asks before copying them. [Chapter 10](README.md#reading-order) shows how to change the `PATH`.

## When something goes wrong

The messages are short. Here are the ones you will see in your first hour:

```text
MEM:\>nosuchcmd
Bad command or file name
MEM:\>type nosuch.txt
File not found
MEM:\>rd \notes
Not a directory
MEM2:\>rd notes
Directory not empty
```

| message | usually means |
|---|---|
| `Bad command or file name` | no `NAME.COM` or `NAME.BAT` in the current directory or on the `PATH`: mistyped, or not installed |
| `File not found` | the file is not in *that directory on that drive*: check the prompt |
| `Not a directory` | you named a directory that does not exist (or is a file) |
| `Directory not empty` | `RD` removes only empty directories |

## Summary of commands

| command | does |
|---|---|
| `VER`, `DATE`, `TIME` | version, date, time |
| `FREE`, `MEM` | disk space (bytes or words), memory (words) |
| `HELP` | list the commands |
| `DIR [/W] [dir]` | list a directory |
| `TYPE file` | print a file |
| `ECHO text`, `>` | print text; send output to a file |
| `MD`, `CD`, `RD` | make, enter, remove a directory |
| `COPY`, `REN`, `DEL`, `MOVE` | copy, rename, delete, move files |
| `drive:` | switch drive (`RAM:`, `C:`, `MEM2:`, ...) |
| `PATH`, `SET` | search path, variables |

## Try it

1. **Everyone.** Make a directory `ME`, put a file `HI.TXT` in it that says your name (`ECHO ... > HI.TXT` from inside it), then go to the top and list it with `DIR ME`.
2. **Newcomers.** Copy that file to the RAM disk (`COPY ME\HI.TXT RAM:`), then `ram:` and `dir`. Switch off and on: is it still there? Is `ME\HI.TXT` still on `MEM2:`?
3. **System builders.** From `CART:`, `TYPE C:\CONFIG.SYS`. Which line chooses the default device, and which turns on byte addressing? Compare with `TYPE MEM:\CONFIG.SYS`.
4. **Students.** `FREE` before and after creating a 15-byte file: how much did it use? And for the directory you made? What does that suggest about how directories are stored?
5. **Advanced.** What happens to `copy mem:\notes\greeting.txt ram:` when you are on `MEM2:`? Explain from the text why the drive in the *file name* wins over the drive in the *prompt*.

---

← [3. First boot and SETUP](03-first-boot-and-setup.md) · [Index](README.md) · 5. Configuration at a glance →
