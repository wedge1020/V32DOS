# Using and programming V32DOS: a tutorial

A tutorial and reference series for **V32DOS**, the DOS for the [Vircon32](http://www.vircon32.com/) fantasy console. It follows the shape of the [v32ref](https://github.com/wedge1020/v32ref) series for the compilers and tools: numbered chapters, each ending with a *previous · index · next* line, real commands with real output, and complete example programs that were built and run.

The series takes you from "I have a cartridge file" to writing your own commands for the system: installing V32DOS on a memory card, working at the prompt, scripting with batch files, configuring the boot with `CONFIG.SYS` and `AUTOEXEC.BAT`, programming in BASIC, assembly and C on the console itself, running Zork, and looking after the system.

This series is part of the V32DOS project. The other documents are the *reference*: [USAGE.md](../USAGE.md) (a short tour), [BUILD.md](../BUILD.md) (building and maintaining), and the documents in [docs/](../docs) (every command, driver and file format). The tutorial teaches; when a detail here disagrees with the system or those documents, trust the system and report it.

> [!NOTE]
> **Status:** the series is complete: chapters 1 to 32 and the quick reference, for V32DOS `20261213-dev`. Every `text` block was produced by running the system.

## Contents

- [Who it is for: six readers](#who-it-is-for-six-readers)
- [Reading order](#reading-order)
- [How to read the examples](#how-to-read-the-examples)
- [Conventions](#conventions)
- [Where things are](#where-things-are)

## Who it is for: six readers

V32DOS is used by people who have never seen a command prompt and by people who write assemblers for a living. Rather than write for an average of the two, the series is laid out in tracks, and every chapter says at the top which readers it is for. You do **not** need to have used DOS (or any command line) before: the first chapters explain what a prompt, a drive and a file are, and the words are defined where they first appear.

| Reader | You... | What the series gives you | Track |
|---|---|---|---|
| **The newcomer** | have never used DOS or a command line, and want to run V32DOS and use it | what the system is, how to get it going, and how to work at the prompt, step by step, with every screen shown | Parts I and II |
| **The system builder** | want the machine to start the way *you* like: your drives, your drivers, your programs | `CONFIG.SYS` and `AUTOEXEC.BAT` from the first line to a tuned setup, partitions and volumes, byte addressing and compression, RAM disks and host disks, and what to do when the boot goes wrong | Parts I to IV |
| **The programmer** | write software, and want to write it *on* the console, not only for it | BASIC, assembly (`ASM`), C (`CC`) and loadable modules: from a first program to a command of your own, with the calls the system gives you | Parts I, II and V |
| **The student** (and the teacher) | are taking, or teaching, a course on operating systems, assembly or compilers | a small, readable OS to study (file system, shell, program loader), a guided tour of how it works, and graded labs with answers | Parts I, II and VI |
| **The advanced user** | know DOS or Unix well, and want to know what is different here and how far it bends | the word-addressed machine and what it does to a file system, scripting limits and tricks, partition types, boot images, host disks, tests and sessions in v32sim | Parts III to VII |
| **The maintainer** | want to change V32DOS itself, or build it from source | the tool chain and the bootstrap archive, `make full`, adding files to `C:` and `B:`, V32BIOS, the test suites and how to debug a failing session | Part VII |

The student track is the bridge between the others. V32DOS is small enough to read, yet it has all the parts of a real system: a boot sequence, a file system with partitions, a shell with pipes, a loader for programs, drivers, and a way to write more programs on the machine itself. Part VI uses it as a lab.

## Reading order

Everyone reads Part I. After that, follow your track; the parts are written so that a newcomer can stop after Part II and lose nothing.

| # | Chapter | Track | What it covers |
|---|---|---|---|
| | **Part I: Getting started** | everyone | |
| 1 | [Introduction](01-introduction.md) | everyone | What an operating system and a DOS are, what V32DOS is and is not, the console it runs on (words, not bytes), the pieces (cartridge, BIOS, memory card, keyboard), what a running system looks like, the six tracks |
| 2 | [Getting it running](02-getting-it-running.md) | everyone | What you need, building the cartridge from the bootstrap archive, the emulator and its keyboard (the v32io patches), running headless in v32sim, a checklist, troubleshooting |
| 3 | [First boot and SETUP](03-first-boot-and-setup.md) | everyone | The three ways to start, what the boot messages mean, SETUP step by step on a blank card, why two volumes, the trap of a single word-addressed volume, restarting from the card, SETUP's shortcuts |
| 4 | [The prompt, drives and files](04-the-prompt-drives-and-files.md) | everyone | The prompt, keys, drives and their names, directories and paths, `DIR` `CD` `MD` `RD` `TYPE` `COPY` `REN` `DEL` `FREE` `MEM`, how a command is found, error messages, getting help |
| | **Part II: Everyday use** | newcomer | |
| 5 | [Working with many files](05-working-with-many-files.md) | newcomer | Wildcards, `COPY` and `MOVE` in earnest, organizing a card, `CHKDSK` after a mistake |
| 6 | [Redirection, pipes and filters](06-redirection-pipes-and-filters.md) | newcomer | `>`, `>>`, `<`, `\|`, `NUL`, `FIND`, `SORT`, `MORE`, keeping pipes off the card with `TEMP` |
| 7 | [Writing text with EDIT](07-writing-text-with-edit.md) | newcomer | Keys, saving, the limits, a first note, a first batch file |
| 8 | [Batch files](08-batch-files.md) | newcomer, system builder | `ECHO`, `SET`, `%1`, `IF`, `FOR`, `GOTO`, `CALL :label`, exit status; a menu, a backup script |
| | **Part III: Configuring the system** | system builder | |
| 9 | [CONFIG.SYS](09-config-sys.md) | system builder | Every line it understands (`DEVICE=` `SHELL=` `RAMDISK=` `PATH=` `BOOT=`), what SETUP wrote and why, editing it safely |
| 10 | [AUTOEXEC.BAT and the PATH](10-autoexec-bat-and-the-path.md) | system builder | What runs at the end of the boot, the search path, variables, `TEMP`, a greeting, per-user commands that shadow the system's |
| 11 | [Setups for different uses](11-setups-for-different-uses.md) | system builder | The plain two-volume card, three volumes with compression, a RAM scratch disk, cartridge-only, a host disk for development; side by side |
| 12 | [When the boot goes wrong](12-when-the-boot-goes-wrong.md) | system builder | The fall-back to `C:`, `Bad or missing Command Interpreter`, a locked volume, `SETUP /R`, a card that will not boot |
| | **Part IV: Storage** | system builder, advanced | |
| 13 | [Partitions, volumes and care](13-partitions-volumes-and-care.md) | system builder | `FDISK`, `FORMAT`, `CHKDSK`, `DEFRAG`, the card's layout, the v32dev mailbox that is never written |
| 14 | [Byte addressing and SpaceSave](14-byte-addressing-and-spacesave.md) | system builder, advanced | Four times the room, compression, what each costs, choosing per volume |
| 15 | [RAM disks and host disks](15-ram-disks-and-host-disks.md) | system builder, advanced | `RAMDISK`, `RAM1:`..`RAM7:`, `V32DEV.SYS`, `DISK:`, booting from a host disk |
| | **Part V: Programming on V32DOS** | programmer | |
| 16 | [BASIC: a first program](16-basic-a-first-program.md) | programmer | `EDIT` then `BASIC`, variables, loops, `INPUT`, subroutines, errors (BASIC has no data files) |
| 17 | [BASIC: graphics and sound](17-basic-graphics-and-sound.md) | programmer | `SCREEN 9`, drawing, `INKEY$`, `PLAY` and `SOUND` |
| 18 | [Tutorial: a BASIC game](18-a-basic-game.md) | programmer | A walk through the structure of `NIBBLES.BAS` |
| 19 | [ASM: your first command](19-asm-your-first-command.md) | programmer, student | `ASM HELLO.ASM`, the module it writes, running it, the assembly language of the console in an hour |
| 20 | [ASM: files, keys and the system calls](20-asm-files-keys-and-system-calls.md) | programmer | `CAT` (reading a file), failing with an exit status, filters and pipes, the keyboard and its codes, the families of system calls |
| 21 | [Modules and the system API](21-modules-and-the-system-api.md) | programmer, advanced | `mod/dosapi.h`, writing a command in C, `v32mod`, drivers, the API version |
| 22 | [CC: compiling C on the console](22-cc-compiling-c-on-the-console.md) | programmer | where `CC` lives and why, `CC -o`, the options, error messages, the small C library, separate compilation, `-S`, what it cannot do |
| 23 | [Games: the screen, the pads and the frame](23-games-the-screen-the-pads-and-the-frame.md) | programmer | The game calls (`gfx_begin`, `gfx_rect`, `gfx_text`, `pad`, `sound`, `frame`) from ASM and C, BASIC's `VSYNC` `PAD` `STICK` `STRIG`, the frame loop, the keyboard as a pad |
| 24 | [Tutorial: Pong](24-tutorial-pong.md) | programmer | One game three times: `PONG.BAS`, `PONG.ASM` and `PONG.C`, side by side |
| 25 | [Tutorial: Snake](25-tutorial-snake.md) | programmer | A grid, a ring of positions, growing and dying, in BASIC, ASM and C |
| 26 | [Tutorial: a scrolling shooter](26-tutorial-scroller.md) | programmer | Scrolling, many objects, collisions, waves and a score, in BASIC, ASM and C |
| 27 | [ZM: Zork and the Z-machine](27-zm-zork-and-the-z-machine.md) | programmer, newcomer | Story files, getting Zork I with `tools/getzork.sh`, playing, `SAVE` and `RESTORE`, what `ZM` does not do |
| | **Part VI: V32DOS as a laboratory** | student, teacher | |
| 28 | [How V32DOS works](28-how-v32dos-works.md) | student | A guided tour: boot, the file system (V32DFS), the shell, the program loader, drivers, the terminal |
| 29 | [Labs](29-labs.md) | student | Graded exercises with answers: read a directory by hand, write a filter, add a command, port a program, break and repair a volume |
| | **Part VII: The system itself** | maintainer, advanced | |
| 30 | [V32BIOS](30-v32bios.md) | maintainer, advanced | POST, the boot menu and order, SETUP, settings on the card, the `B:` install disk, boot images, when nothing boots |
| 31 | [Building and changing V32DOS](31-building-and-changing-v32dos.md) | maintainer | The bootstrap archive, the targets, what to rebuild after what, adding a command to the system (tried end to end), `C:` and `B:`, versions, cleaning |
| 32 | [Testing and debugging with v32sim](32-testing-and-debugging-with-v32sim.md) | maintainer, advanced | Typed sessions and golden screens, breakpoints at C level, the profiler |
| | [Quick reference](quick-reference.md) | everyone | Drives and files, every command, redirection, keys, batch files, `CONFIG.SYS`, the system calls most used, the host tools, messages |

## How to read the examples

- **`text` blocks** are what appeared on the console's 80 x 24 text screen, copied from real runs in [v32sim](https://github.com/wedge1020/v32sim). The text before `>` in the prompt (`MEM2:\>`) is the prompt; what you type follows it.
- **`sh` blocks** are commands you type on your *host* computer (Linux, macOS, or MSYS2 on Windows). A line that starts with `$ ` is a command, and the text after it is its output.
- **`bat` blocks** are batch files for V32DOS itself (not Windows).
- **`c`, `asm` and `basic` blocks** are programs. A complete program is printed in the chapter, so that you can type it in.
- Notes come in GitHub's boxes: *Note* for something worth knowing, *Tip* for a better way, *Important* for something that can cause problems, *Warning* for something that can lose work. Text for one reader only is marked **Programmers:**, **Students:** or **Advanced:** and can be skipped by everyone else.

Every chapter ends with a line of links: previous chapter, this index, next chapter.

## Conventions

- **Words, not bytes.** The console's memory is made of 32-bit *words*. In V32DOS the size of a file or a volume is counted in words unless the text says *bytes* (a byte-addressed volume, chapter 14). The listings on screen say which: `4,777 words` or `494,515 bytes`.
- **Names.** Drives are written the way the prompt writes them: `MEM:`, `MEM2:`, `RAM:`, `CART:` (or `C:`). Names of commands and files are in capitals, as V32DOS shows them; V32DOS does not mind which case you type.
- **The prompt** is `MEM:\>` for the first volume of the card, `MEM2:\>` for the second, `CART:\>` for the install disk in the cartridge, `B:\>` or `BIOS:\>` for the one in V32BIOS. Which one you see after the boot depends on how the card was installed (chapter 3).
- **Screen.** A text screen of 80 columns by 24 rows. The keyboard is described in [chapter 2](02-getting-it-running.md#the-keyboard).
- **Versions.** The series describes V32DOS `20261206-dev`, built with v32cc `20261205-dev`, v32as `20261205-dev`, v32opt `20261205-dev` and v32sim `20261205-dev`, and the official development tools v26.11.05.
- **Real output.** Every `text` block of console output was produced by running the system in v32sim with a scripted keyboard, so that it can be re-run. The clock is fixed in the captures (`01-01-2026`); free-space figures are those of a fresh 1 MB card.

## Where things are

```text
tutorial/
    README.md          this index
    01-introduction.md ... 32-testing-and-debugging-with-v32sim.md   the numbered chapters
    quick-reference.md   the one-page lookup
    img/                 the screenshots
```

Next: [Introduction](01-introduction.md) · Up: [V32DOS README](../README.md)
