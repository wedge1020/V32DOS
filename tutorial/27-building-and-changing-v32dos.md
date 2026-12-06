# 27. Building and changing V32DOS

**Readers:** maintainers, and anyone who wants a command of their own **inside** the cartridge instead of on a card. [Chapter 2](02-getting-it-running.md) built V32DOS once. This chapter is how the build is organised, how to add a command to the system, how to change a version, and what to rebuild after what. `BUILD.md` in the source is the full reference; this is the path through it.

## Contents

- [The pieces of the build](#the-pieces-of-the-build)
- [The bootstrap and the environment](#the-bootstrap-and-the-environment)
- [The targets](#the-targets)
- [What to rebuild after what](#what-to-rebuild-after-what)
- [Worked example: adding a command](#worked-example-adding-a-command)
- [Adding a file to `C:` or `B:`](#adding-a-file-to-c-or-b)
- [Versions](#versions)
- [Cleaning, and sharing the project](#cleaning-and-sharing-the-project)
- [When the build says no](#when-the-build-says-no)
- [Try it](#try-it)

## The pieces of the build

V32DOS is built in four layers, each made from the one before:

```text
 tools/*.c      host programs (v32mem, v32mod, v32pack, v32rom, ...) built with your C compiler
     │
 mod/*.c        every command that is a program, built by v32mod into module files,
     │          and baked into one generated header, mod/modfiles.h
     │
 V32DOS.c       the kernel, compiled by v32cc (C to assembly), assembled by v32as,
     │          packed by packrom into bin/V32DOS.v32, the cartridge
     │
 bios/          V32BIOS, with the kernel and a ROM volume linked into it: bin/V32BIOS.v32
```

The **compiler, assembler and simulator** are not part of V32DOS. They come from the **bootstrap archive**, which unpacks and builds them under the project's own `toolchain/`. Nothing is installed outside the project directory.

## The bootstrap and the environment

Once, per source tree (about a minute and a half):

```text
make bootstrap BOOT=bootstrap/V32DOS-bootstrap-YYYYMMDD.tar.gz
```

This unpacks the sources of v32cc (the compiler and its C library), v32as, v32opt and v32sim; builds all of them; and builds the official tools V32DOS needs (`packrom`, `wav2vircon`, `png2vircon`, and `StandardBios.v32`, the stock BIOS the tests use). The result is `toolchain/bin`.

In **each new shell**, put it on the path:

```text
. tools/env.sh
```

Everything below assumes it. Its absence is the most common cause of trouble: `v32cc: command not found`.

> [!NOTE]
> **Maintainers:** the compiler and assembler are *upstream* projects. A V32DOS tree builds from their bootstrap archive as it is; a change to one of them is a change to the archive, not to this tree. `docs/BOOTSTRAP.md` says how the archive is made and what V32DOS needs from it.

## The targets

`make full` builds everything, in about eight seconds on a tree that has been built before. The targets, from the smallest:

| command | builds | products |
|---|---|---|
| `make tools` | the host programs | `bin/v32mem`, `v32mod`, `v32pack`, `v32rom`, `v32frag`, `v32link` |
| `make mods` | every module | `obj/mod/*.COM`, `*.SYS`, and `mod/modfiles.h` |
| `make cc` | `CC.COM` and `V32AS.COM`, the compilers on the console | `mod/ccfiles.h` |
| `make cart` | the cartridge (needs the modules) | `bin/V32DOS.v32` |
| `make` | `cart` and `tools` | |
| `make bios` | V32BIOS, the whole chain | `bin/V32BIOS.v32` |
| `make full` | all of the above | |
| `make opt`, `make bios-opt` | optimised versions, through `v32opt` | `bin/V32DOSOpt.v32` ... |
| `make version V=today` | stamps the version everywhere | |
| `make clean`, `make bios-clean` | removes build products | |

Each step prints one short line, cut to the width of the terminal:

```text
  MODS    mod/*.c -> mod/modfiles.h
  CC      V32DOS.c -> obj/V32DOS.asm
  AS      obj/V32DOS.asm
  PACK    bin/V32DOS.v32 (14108644 bytes)
  CC      V32BIOS.c -> obj/V32BIOS.asm
  PACK    bin/V32BIOS.v32
  LINK    kernel into bin/V32BIOS.v32
v32link: BIOS 207259 words, window 393216, kernel 0x10060000, all 461634 (44%)
```

`make V=1` shows the full commands. Errors and warnings are always shown in full, and a failing step ends the build with its status.

## What to rebuild after what

| you changed | run |
|---|---|
| `src/*.c`, `V32DOS.c` | `make full` |
| a `mod/*.c`, or `mod/dosapi.h` | `make full`. (A change to `dosapi.h` changes the API: every module is rebuilt.) |
| `mod/inc/*.h`, the headers of the `CC` library | `make cc`, then `make full` |
| `bios/romvol-extra/` | `make bios` |
| `bios/*.c`, `bios/src`, `bios/inc`, BIOS assets | `make bios` |
| `examples/*.BAS`, `*.ASM` | `make bios` (they are staged onto `B:`) |
| the compiler or assembler | `make clean bios-clean`, bootstrap again, `make full`, then the tests |

If a build will not pick up a change, the build is wrong rather than your change: say so, and `make clean bios-clean`. A removed command is the usual case, because `make` has no way to know a file went.

## Worked example: adding a command

`LINES`, the file counter of [chapter 21](21-modules-and-the-system-api.md), becomes a system command. Four edits and a build.

**1. The source.** Save it as `mod/lines.c`:

```c
/* LINES.C -- count the lines and characters of a file:  LINES name */
#include "dosmod.h"

void main(void)
{
    int h, c, lines = 0, chars = 0;

    h = os->fopen(os->args, 0);
    if (h < 0) {
        os->print_error();
        os->set_errorlevel(1);
        return;
    }
    while ((c = os->fgetc(h)) >= 0) {
        chars++;
        if (c == '\n')
            lines++;
    }
    os->fclose(h);
    os->putd(lines);
    os->puts(" lines, ");
    os->putd(chars);
    os->puts(" characters\n");
}
```

**2. The build list.** In `mod/build.sh`, add the name to the list of programs:

```sh
for m in hello keys zm asm ... chkdsk defrag lines; do
```

**3. The table of command files.** In `src/cmdtab.c`: raise `DOS_PROGS` by one, add the file name to `prog_file[]`, and say which data to put in it, with the next free index (here 34):

```c
#define DOS_PROGS 35
...
    "DEFRAG.COM",
    "LINES.COM"
};
...
    prog_data[34] = modfile_lines;
    prog_size[34] = MODFILE_LINES_SIZE;
```

**4. Build.**

```text
. tools/env.sh
make full
```

And try it, on the cartridge and in the BIOS:

```text
MEM2:\>dir c:\dos\lines*

 Volume in CART: is V32DOS INSTALL DISK
 Directory of CART:\DOS

LINES.COM                 736 words
MEM2:\>lines c:\readme.txt
44 lines, 1795 characters
MEM2:\>lines nosuch
File not found
```

and `B:\DOS\LINES.COM` is there too, 736 bytes: the ROM volume of the BIOS is staged from the same build.

Why four edits? The modules are built *by name* (`build.sh`); the kernel does not find them on its own, it lists them in `cmdtab.c` so that `DIR C:\DOS` shows them and so that the command table knows the size of the array. A command missing from either is the failure shown in [When the build says no](#when-the-build-says-no).

## Adding a file to `C:` or `B:`

The two read-only volumes are made at build time:

- `C:` is made from tables baked into the cartridge: the module files above, a table of text files, the headers and sources of the `CC` samples, and an optional `\GAMES` ([chapter 23](23-zm-zork-and-the-z-machine.md)).
- `B:` is staged from `bios/romvol/` and the files in `bios/romvol-extra/`. To put a file on `B:`, put it in `romvol-extra/` and `make bios`. To **remove** one, remove it from both `romvol-extra/` and `romvol/`.

The size of `B:` is limited by the BIOS window (chapter 26: 393,216 words, and the build refuses above 90%), and the build prints how much is used.

## Versions

The version is `DOS_VERSION` in `V32DOS.c`: that is the one place it is set. `make version` shows it and re-stamps the places that repeat it:

```text
make version                         # show it
make version VERSION=20261123-dev    # set it first (or V=today)
make version BV=1.01                 # V32BIOS's own version
```

The scheme is `YYYYMMDD`, with `-dev` while the tree is not a release. After a version change, run the tests ([chapter 28](28-testing-and-debugging-with-v32sim.md)): the `VER` line is masked in the expected screens, so a version change alone breaks nothing.

Write `V32DOS` in capitals in anything you name after it (`bin/V32DOS.v32`, scripts, docs).

## Cleaning, and sharing the project

- `make clean` removes `bin/`, `obj/`, `put/`, `toolchain/`, any `.zip`, **and any `.patch` file in the project directory**, and `../V32DOS-project-*.zip`. Keep your patches somewhere else, or commit them first.
- `make bios-clean` removes the BIOS's build products and its generated ROM volume files. It does not touch `toolchain/`.
- `make archive` runs `make clean` first, then writes `../V32DOS-project-YYYYMMDD.zip`, without `obj/` and `bin/`.

> [!IMPORTANT]
> **`make archive` does not leave out a story file.** If you ran `tools/getzork.sh`, `games/*.Z3` and `bios/romvol-extra/GAMES/` go into the archive, and the story is not ours to hand on. Run `make games-clean` before an archive you give to anyone.

## When the build says no

| symptom | usual cause |
|---|---|
| `v32cc: command not found` | you did not `. tools/env.sh` in this shell |
| the cartridge halts at start, or `HELLO` crashes | a build without `--null 0`: the Makefile passes it, custom commands must too |
| a command is missing from the prompt but its `.c` is there | not in `mod/build.sh` and `src/cmdtab.c`, or `DOS_PROGS` not raised |
| a removed command is still on `B:\DOS` | stale files: `make clean bios-clean` |
| a file removed from `romvol-extra/` is still on `B:` | also remove it from `bios/romvol/` |
| `embedkernel: ... use N of the 393216 words of the window` | `B:` and the BIOS are over 90% of it |
| `png2vircon not built` during bootstrap | `libpng-dev` is missing: no BIOS logo |
| `v32sim not built` | `libreadline-dev` is missing: the test suite will not run |
| `unexpected start section` when building a module | the compiler and the assembler are from different bootstraps: use one archive |

## Try it

1. **Maintainers.** Build the tree from scratch in a new directory: bootstrap, `. tools/env.sh`, `make full`. Time each step.
2. **Maintainers.** Add `LINES` to your tree as above. Then make a deliberate mistake: leave out the edit of `cmdtab.c` and see what the build says and what the prompt does.
3. **Maintainers.** Change the version to `YYYYMMDD-dev` with today's date. Which files change? (`git diff`, or compare two trees.)
4. **Programmers.** Read `mod/build.sh`. Which modules are built as drivers, which as programs, and which as a boot image? What does the script do if one of them fails to build?
5. **System builders.** Put a text file on `B:` with `romvol-extra/`. Read it from `B:\` in the emulator.
6. **Advanced.** Build the optimised cartridge, `make opt`, and compare the size of `bin/V32DOSOpt.v32` with `bin/V32DOS.v32`.

Next: [testing and debugging with v32sim](28-testing-and-debugging-with-v32sim.md).

---

← [26. V32BIOS](26-v32bios.md) · [Index](README.md) · [28. Testing and debugging with v32sim](28-testing-and-debugging-with-v32sim.md) →
