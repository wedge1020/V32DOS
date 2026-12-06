# 1. Introduction

**Readers:** everyone. Newcomers read it all; programmers and students will want the sections on the machine and the moving parts; advanced users can skim to [What V32DOS is not](#what-v32dos-is-not).

This chapter says what V32DOS is, what it runs on, and what you will have in front of you when it works. There is almost nothing to type yet; [chapter 2](02-getting-it-running.md) is where you get it running. If you already know what a DOS is, skip to [what V32DOS is](#what-v32dos-is).

## Contents

- [What a DOS is](#what-a-dos-is)
- [The console](#the-console)
- [What V32DOS is](#what-v32dos-is)
- [What V32DOS is not](#what-v32dos-is-not)
- [The pieces](#the-pieces)
- [Drives](#drives)
- [Commands are files](#commands-are-files)
- [What you can do with it](#what-you-can-do-with-it)
- [The moving parts of a running system](#the-moving-parts-of-a-running-system)
- [How to use this series](#how-to-use-this-series)

## What a DOS is

When you switch a computer on, something has to start the programs you want to use, keep track of the files you have saved, and let you type to it. That something is an **operating system**. The first personal computers of the 1980s ran very small ones that you talked to by typing lines of text, and the best known was MS-DOS: *Disk Operating System*.

A DOS has three jobs, and so does V32DOS:

1. **A prompt.** A line on the screen, such as `MEM:\>`, where you type a **command** and press ENTER. A program called the *command interpreter* or *shell* reads what you typed and does it.
2. **Files.** Your work is kept in named **files**, in **directories** (folders), on **drives**. A drive is a place that holds files: a disk, a memory card, a block of memory.
3. **Programs.** A command is usually the name of a program: a file that holds code. Typing its name loads it into memory, runs it, and returns you to the prompt.

That is nearly all of it. There are no windows, no mouse and no icons. What you get in exchange is a system you can understand completely, and that is the idea of this series.

> [!NOTE]
> **Newcomers:** you do not need to remember anything from MS-DOS, and you do not need to know that it existed. Everything you need is explained when it first appears. Where V32DOS behaves like MS-DOS on purpose (the prompt, `DIR`, `COPY`, batch files), the commands will be familiar to anyone who knows it; where it differs, the text says so.

## The console

V32DOS runs on the **Vircon32**, a *fantasy console*: a game console that was never made as a product, defined by a specification instead, and implemented by emulators (and by real hardware that people have built). It is small, simple and completely specified. The numbers that matter for a DOS (see the [system quick reference](https://github.com/wedge1020/v32ref/blob/main/asmref.md#system-quick-reference)):

| | |
|---|---|
| CPU | 32-bit, 15 million cycles a second |
| Screen | 640 x 360 pixels at 60 frames a second; V32DOS draws an 80 x 24 text screen on it |
| RAM | 4M words, which is 16 MB |
| Cartridge | one read-only file (`.v32`): the program, textures and sounds, up to 128M words |
| Memory card | **256K words (1 MB)**, kept between sessions: your files live here |
| Gamepads | four; a **keyboard** can be one of them (a `v32kbd`, see [chapter 2](02-getting-it-running.md#the-keyboard)) |

There is no disk and no operating system underneath. The console starts a small program, the **BIOS**, which shows a logo and then runs the cartridge. After that, the cartridge's code owns the whole machine.

### Words, not bytes

The one fact about the Vircon32 that shapes everything in V32DOS: **it has no bytes.** Memory is made of 32-bit *words*, an address names a word, and sizes are counted in words. A character of text is normally stored in a whole word, which wastes three quarters of it.

So V32DOS has two ways to keep files, and you will meet both:

| | one character takes | a 1 MB card holds | needs |
|---|---|---|---|
| **word addressed** (the default) | one word | roughly 230,000 characters | nothing |
| **byte addressed** | a quarter of a word | about four times as much | the `BYTEADDR.SYS` driver |

A **volume** (a formatted area of the card, a drive) is one or the other, and the listing on screen tells you which: `4,777 words` for a word-addressed volume, `494,515 bytes` for a byte-addressed one. A third kind of volume, **compressed**, can hold two to six times more again, and chapter 14 explains it. For now: *words* and *bytes* in a listing are different units, and the second kind holds more.

> [!NOTE]
> **Students:** this is the first thing to notice about the design. A conventional file system numbers *bytes*; this one numbers *words*, and byte addressing is a layer on top, loaded as a driver. Whole chapters of the series (14, 24) are about what that costs and what it buys.

## What V32DOS is

**V32DOS** is a DOS for the Vircon32. In the words of the project, it is a command interpreter, a file system and a small set of tools that run on the console itself, in the emulator or on real hardware. You type on a keyboard, files live on the memory card, in RAM or in the cartridge, and the whole system down to its own assembler is built with the `v32cc` C compiler.

What you get at the prompt:

- **Drives.** The memory card (`MEM:`, split into up to eight volumes), RAM disks (`RAM:` and up to seven more), the read-only install disk inside the cartridge (`C:`), and, with the optional BIOS, a second one (`B:`). Host disks (`DISK:`) let files of your own computer appear as drives.
- **A real shell.** `PATH`, batch files with `IF`, `FOR`, `CALL` and `%variables%`, redirection and pipes, wildcards, a command history, and Ctrl-C.
- **Storage that stretches.** Word-addressed, byte-addressed and compressed volumes side by side on a partitioned card.
- **Programs.** `EDIT`, a text editor; `BASIC`, an interpreter in the style of QBasic with graphics and sound; `ASM`, an assembler that writes new commands on the console itself; `CC`, a C compiler that does the same; `ZM`, a Z-machine interpreter that plays text adventures such as Zork; and the utilities (`FIND`, `SORT`, `MORE`, `CHKDSK`, `DEFRAG`, `FDISK`, `FORMAT`, ...).
- **Loadable modules.** Drivers and programs are code read from a file at run time. That is how a command is added without touching the system, and it is how `ASM` and `CC` produce commands.

> [!NOTE]
> V32DOS was written with the help of Claude (an AI), as the project's README says plainly. You are welcome not to use it; the series describes what the system does, and it does it, as far as the tests and real hardware tell.

## What V32DOS is not

It helps to be exact, because the name suggests more than there is.

- **It is not MS-DOS, and it runs no PC programs.** It has MS-DOS-style commands because they are a good interface, not for compatibility. Programs are `.COM` files of its own kind, and the file system is its own: *V32DFS*.
- **It is not a complete operating system.** There is one program at a time, no multitasking, no memory protection, no users. Programs call the system through a table of functions (the *module API*, chapter 21) that the loader hands them.
- **It does not need V32BIOS, but it needs the cartridge.** The V32DOS cartridge (`V32DOS.v32`) carries the kernel. A memory card holds your files and the boot scripts, but it is **not yet a complete system by itself**: keep the cartridge inserted. The optional V32BIOS, described next, carries a second copy of the kernel.
- **It is not finished.** Version numbers are dates (`20261206-dev`), compatibility between versions is not promised yet, and a new version may ask you to reformat a card. Keep a copy of anything you care about somewhere else.

## The pieces

Four things take part. [Chapter 2](02-getting-it-running.md) shows how to get each one.

| Piece | What it is | Needed? |
|---|---|---|
| **`V32DOS.v32`** | the cartridge: the kernel, the shell, the file system, and a read-only install disk, `C:`, which holds every command as a file | always |
| **`V32BIOS.v32`** | a companion BIOS (an Award-style power-on self test, a SETUP screen with settings kept on the card, a boot menu) with a second kernel and install disk, `B:`, inside it | optional; with it you can install V32DOS on a card and boot from the card or a host disk |
| **a memory card** | 1 MB that survives power off: your files, `CONFIG.SYS`, `AUTOEXEC.BAT`, the commands you installed | optional but recommended |
| **a `v32kbd` keyboard** | the keyboard device of the v32io project on a gamepad port (port 2 by default: software counts the ports 0 to 3, the emulator's menus 1 to 4, so it shows as "Gamepad 3") | needed for BASIC's `INKEY$`; otherwise you can type with a gamepad and an on-screen keyboard |

The cartridge is the system; the card is your data. Because the cartridge is read-only, a command that comes from `C:` is the same on every console; to change what a command does you put a file of the same name earlier on the search path (chapter 10), and the system's own is untouched.

## Drives

A **drive** is a place that holds files, and has a name that ends in a colon. The names you will see at once:

| name | also | what |
|---|---|---|
| `MEM:` | `M:`, `MEMCARD:` | the memory card; its other volumes are `MEM2:` .. `MEM8:` |
| `RAM:` | `R:` | a RAM disk, empty at power off; `RAM1:` .. `RAM7:` on request |
| `CART:` | `C:` | the install disk inside the cartridge: read-only, holds every command |
| `BIOS:` | `B:` | the install disk inside V32BIOS (only when it is present) |
| `DISK:` | `D:` | host disks (`DISK2:` .. `DISK8:`), once `V32DEV.SYS` is loaded |

Typing a drive name alone makes it the **current drive**: `RAM:` switches to the RAM disk, `C:` to the install disk. The **prompt** always shows the current drive and directory, so you always know where you are. [Chapter 4](04-the-prompt-drives-and-files.md) does this by hand, with output.

## Commands are files

In most systems the commands are part of the shell. In V32DOS **nearly every command is a file** that you can list, copy and replace. `DIR C:\DOS /W` shows them:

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

The exceptions (`CD`, `PATH`, `SET`, `EXIT`, and a bare drive name such as `RAM:`) change the shell's own state, so there is nothing to load. Everything else is found by name, in the directories of the **search path**. This one idea does a lot of work: it is why you can make your own command by copying a file, why a program of yours is a command as soon as it is in the right directory, and why this series can teach you to write commands in BASIC, in assembly and in C ([Part V](README.md#reading-order)).

## What you can do with it

Depending on who you are:

- **Use it as a small computer.** Write notes with `EDIT`, keep files on the card, write batch files that do chores, play text adventures with `ZM`, run the BASIC games that come with it.
- **Set it up your way.** Partition the card into volumes, pick word, byte or compressed storage for each, decide what loads at boot with `CONFIG.SYS`, and what runs after it with `AUTOEXEC.BAT`.
- **Program it, on itself.** Write BASIC with `EDIT` and run it with `BASIC`. Write assembly and turn it into a command with `ASM`. Write C and do the same with `CC`. None of this needs a host computer once the system is built.
- **Study it.** The kernel is a few thousand lines of C, the modules are one C file each, and a test harness types sessions at it and compares the screen. [Part VI](README.md#reading-order) is a guided tour.

## The moving parts of a running system

For readers who like to see the machine at work. When the console starts with the V32DOS cartridge, this is what happens, and each step is the subject of a later chapter:

```mermaid
flowchart TD
    BIOS["console BIOS<br/>(or V32BIOS: POST, SETUP, boot menu)"] --> CART["V32DOS.v32 starts<br/>kernel, file system, shell"]
    CART --> BOOTDEV{"a V32DOS card<br/>in the slot?"}
    BOOTDEV -- no --> CARTBOOT["boot device = CART:<br/>(AUTOEXEC.BAT offers SETUP)"]
    BOOTDEV -- yes --> MEMBOOT["boot device = MEM:"]
    MEMBOOT --> CONFIG["read CONFIG.SYS<br/>(drivers, RAM disk, PATH, default drive)"]
    CARTBOOT --> CONFIG
    CONFIG --> SHELL["find COMMAND.COM<br/>(the shell)"]
    SHELL --> AUTO["run AUTOEXEC.BAT"]
    AUTO --> PROMPT["the prompt: MEM2:\>"]
    PROMPT --> LINE["you type a line"]
    LINE --> FIND["find NAME.COM or NAME.BAT<br/>in the current directory, the PATH, then C:\DOS"]
    FIND --> RUN["load the program into RAM, run it, free it"]
    RUN --> PROMPT
```

- The **kernel** is C code in the cartridge. It draws the text screen, reads the keyboard, and implements the file system.
- The **file system**, V32DFS, is the same code for every kind of drive: the memory card's volumes, RAM disks, the read-only install disks and host disks all look alike to the commands.
- The **loader** reads a program file into free memory, adjusts the addresses inside it for wherever it landed (a *relocation*), runs it, and gives the memory back. Commands that are not programs yet are small *stubs* that say which built-in routine to run.
- The **shell**, `COMMAND.COM`, is itself a file; `CONFIG.SYS` can name another one.

> [!NOTE]
> **Advanced:** that a boot with no prepared card still gives a working prompt (on `CART:`) is deliberate: the cartridge must be able to run on a console with no card at all, and to install itself onto one. The converse is also true today: with the stock BIOS a card alone does not start V32DOS, the cartridge has to be there; with V32BIOS the kernel inside the BIOS can boot from the card ([chapter 3](03-first-boot-and-setup.md)).

## How to use this series

Start with the table of readers in the [index](README.md#who-it-is-for-six-readers) and follow your track. Every chapter begins with the readers it is for. The captured screens were typed by a script, so a screen here is what the system printed for that input, not what the author remembered; if yours differs, trust yours and say so.

Do the exercises. At the end of each chapter there are a few short ones ("Try it"), marked for the reader they suit. They are the way to be sure that you have it.

Next, [get the system running](02-getting-it-running.md).

---

[Index](README.md) · [2. Getting it running](02-getting-it-running.md) →
