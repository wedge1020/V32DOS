# 21. Modules and the system API

**Readers:** programmers, students and maintainers. Chapters [19](19-asm-your-first-command.md) and [20](20-asm-files-keys-and-system-calls.md) wrote commands in assembly. Here is what those commands *are*, how the same command looks in C, and how the table of system calls is kept stable.

## Contents

- [What a module is](#what-a-module-is)
- [A command in C](#a-command-in-c)
- [Building it on the console](#building-it-on-the-console)
- [Building it on your computer: v32mod](#building-it-on-your-computer-v32mod)
- [The rules of a module](#the-rules-of-a-module)
- [Programs, drivers and boot images](#programs-drivers-and-boot-images)
- [The API and its version](#the-api-and-its-version)
- [Try it](#try-it)

## What a module is

A **module** is a file of code the system can load: a `.COM` command, or a `.SYS` driver. It begins with the magic `V32M`, then a header, then the code, and two lists of **relocations** (the words that hold addresses, which the loader adjusts to wherever it put the module). That is the whole executable format of V32DOS: there is no `.EXE`.

When you type a name, the shell finds `NAME.COM`, sees the magic, and hands the file to the loader. The loader checks the header, the sizes and a checksum, finds memory, relocates the code, runs `main`, and frees the memory when the command returns. Your command never knows where in memory it is, and does not need to.

A module has **no C library**. It talks to V32DOS through one table of function pointers, `os`, which the loader hands it. The table is declared in `mod/dosapi.h`; a module includes `dosmod.h`, which includes it. Everything you called by hand in chapter 20, `os_fopen`, `os_putc`, is a member of that table.

## A command in C

`LINES` counts the lines and characters of a file. In assembly it would be about 150 lines; in C it is the lines you would expect:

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

Compare it to `CAT` of chapter 20. It is the same program: `os->fopen(os->args, 0)` is the `mov`, `iadd`, `call` of the first block; `if (h < 0)` is `ilt` and `jt`; the `while` is `_next:` and `jmp _next`. **That is the point of chapter 20**: the C is not magic, it is the pattern with the bookkeeping done for you.

## Building it on the console

`CC` compiles it, on the console, with no computer. Put `LINES.C` on the card (type it with `EDIT`, or `COPY` it from a disk, [chapter 7](07-writing-text-with-edit.md)) and:

```text
MEM2:\>cc lines.c
156 words, 9 code and 10 data relocations -> _CCTMP.COM
LINES.COM written
MEM2:\>lines hello.bas
3 lines, 67 characters
MEM2:\>lines nosuch.txt
File not found
```

The compiler has a chapter of its own ([chapter 22](22-cc-compiling-c-on-the-console.md)). For now: it runs the C compiler, then the assembler ([chapter 19](19-asm-your-first-command.md)'s `ASM`) on what it wrote, and the module is `LINES.COM`, 736 bytes, next to the source. The line "156 words, 9 code and 10 data relocations" is the assembler's report: 156 words of code and data, and nineteen address words for the loader to fix.

The program counted 67 characters in `HELLO.BAS`: the same 67 `DIR` shows.

## Building it on your computer: v32mod

The same module is built on the host with `v32mod`, the tool that built every command on the cartridge:

```text
v32mod -p -o LINES.COM mod/lines.c
```

`v32mod` runs the C compiler (`v32cc`) and the assembler (`v32as`) on your computer, which must have both on its path (they are in the bootstrap; chapter 27 covers building). Its options:

| option | does |
|---|---|
| `-p` | build a **program** (a `.COM` command) |
| `-d` | build a **driver** (a `.SYS`) |
| `-b` | build a **boot image** (code that runs with no system under it) |
| `-o FILE` | the output file |
| `-I DIR` | add an include directory (the source's own directory is always searched) |
| `-w DIR` | keep the intermediate files in `DIR` to look at |
| `-c NAME FILE.H` | also write the module as a C array, which is how a module is baked into the cartridge |

For the standard commands, `make mods` builds every module and the list of them for the cartridge.

The console `CC` and the host `v32mod` make the same modules: the assembler on the console, `ASM.COM`, is byte for byte the assembler inside `v32mod`, and a test checks it on every module in the tree.

## The rules of a module

1. **`#include "dosmod.h"`** and call the system through `os->`.
2. **`os` must be the first global** in the file. It is data word 0, because the loader writes the table pointer there. `v32mod` refuses a module where it is not. A file that includes `dosmod.h` and declares no global before using it is fine.
3. **No C library**: no `printf`, no `malloc` (the table's `os->malloc` is the one), no `<string.h>`. The table has `slen`, `scopy`, `streq`, `upch` and friends for text. The cartridge's own commands use `mod/modio.h`, a small `printf` of their own.
4. **Memory is shared.** A module shares the stack and the address space with the system. Nothing stops a wild write, and a module that overwrites the system takes the console with it. There is no overlap protection yet.
5. **Memory is in words**, `os->malloc(n)` counts words, and a `char` is a word.
6. **Stay in `main`.** The command is `void main(void)`; when it returns, the memory goes. A command has no `exit` and no `argc`: its arguments are the one string `os->args`.

The limit on a module's size is 524,288 words.

## Programs, drivers and boot images

| kind | built with | what it does | after `main` |
|---|---|---|---|
| program | `-p`, `.COM` | **is** the command; arguments in `os->args` | freed |
| driver | `-d`, `.SYS` | fills in a `struct dos_driver` and calls `os->driver_register()` | **stays** in memory |
| boot image | `-b` | runs with nothing under it (no `os`); installed with `SYS` for the BIOS to start | never loaded by V32DOS |

A driver is how V32DOS gets a disk it did not come with. `BYTEADDR.SYS` teaches it byte addressing, `SPACESAVE.SYS` compression, `V32DEV.SYS` the host disks of chapter 15. A driver is loaded by a `DEVICE=` line in `CONFIG.SYS` ([chapter 9](09-config-sys.md)); with a bare name it looks in the root of the boot device, then `C:\`, then `C:\DOS`.

A driver is a struct of function pointers: the storage layer and `CONFIG.SYS` reach it only through that struct, and the fields that do not apply to it stay empty. Reading `mod/byteaddr.c` beside `struct dos_driver` in `mod/dosapi.h` is the way in; it is short.

The loader refuses what does not suit it, and says so:

| message | meaning |
|---|---|
| `... is not a module file` | the file does not begin with the magic |
| `bad module header`, `damaged module file` | the header or checksum is wrong |
| `needs a newer V32DOS` | built for a newer API than this system has |
| `Not enough memory to load ...` | no room |
| `Bad or missing driver: NAME` | a `DEVICE=` line it could not use |

A driver run as a program, or a program loaded as a driver, is refused too.

> [!NOTE]
> **Everyone:** a *program* does not stay. That is why a loaded driver is a one-way door: there is no unload. A driver stays until you reset.

## The API and its version

The table `os` is an **API**, and it has a version, `DOSAPI_VERSION`, now **19**. The rules that keep old commands working:

- **Append only.** A new member is added at the **end** of `struct dos_api`. No member is removed, moved or changed, so a module built last year reads the same words at the same places.
- **Each module records the version it was built against.** The loader refuses one built for a *newer* API than this system (`needs a newer V32DOS`), and one older than the oldest it still supports (version 15, since versions 6 and 7 changed the layout of the device table and the driver).
- **A module can ask.** `os->version` is the system's version, an integer, not a function; a command that uses a member added in version 12 checks `os->version >= 12` first, or declares `-a 12` when it builds (`CC -a N`).

`mod/dosapi.h` has the history: what each version added (the keyboard and terminal calls, the version 9 error level, `exec` in version 19). `docs/MODULES.md` lists them one per heading. A module author's life is simple: write against the newest, and say so.

## Try it

1. **Everyone.** Type, compile and run `LINES.C`. Compare its answer with `DIR`'s byte count for the same file.
2. **Programmers.** Add a count of **words** to `LINES.C` (a word is a run of non-blanks). What does the loop need that the line counter does not?
3. **Programmers.** Make `LINES` read several files: `os->args` is one string, so find the blanks. Which `os->` calls help?
4. **Programmers.** Compile it again with `CC -S lines.c` and read `LINES.ASM`. Find the `fopen` call and the `ilt`.
5. **Students.** Why must `os` be the first global? What would the loader have to do differently if it could be anywhere?
6. **Students.** The API is append-only. What breaks if a member is *inserted* in the middle?
7. **Maintainers.** Find a member in `mod/dosapi.h` that was added in version 15 or later, and the `mod/` command that uses it.
8. **Advanced.** Read `mod/hello.c` (it prints the devices `os->state` shows) beside `docs/MODULES.md`. Which table entries does it touch directly, not through functions?

Next: [CC: compiling C on the console](22-cc-compiling-c-on-the-console.md).

---

← [20. ASM: files, keys and the system calls](20-asm-files-keys-and-system-calls.md) · [Index](README.md) · [22. CC: compiling C on the console](22-cc-compiling-c-on-the-console.md) →
