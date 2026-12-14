# 22. CC: compiling C on the console

**Readers:** programmers, students and advanced users. `CC` turns a C source file into a command, on the console, with no computer. It is the compiler [chapter 21](21-modules-and-the-system-api.md) used for `LINES`; this chapter is what you need to use it well, and where its limits are.

## Contents

- [What it is](#what-it-is)
- [Where it lives](#where-it-lives)
- [The first compile](#the-first-compile)
- [The options](#the-options)
- [When the source is wrong](#when-the-source-is-wrong)
- [The small C library](#the-small-c-library)
- [Several files: objects](#several-files-objects)
- [Looking at what it wrote](#looking-at-what-it-wrote)
- [What it cannot do](#what-it-cannot-do)
- [Try it](#try-it)

## What it is

`CC` is the same C compiler (`v32cc`) that builds V32DOS, packed as one module, plus the assembler `ASM` of [chapter 19](19-asm-your-first-command.md). Given a C file it compiles it to assembly, assembles that to a module, and writes `NAME.COM` next to the source. The language is all of v32cc's C; what is different from a PC compiler is what you may call: a program is a **module** ([chapter 21](21-modules-and-the-system-api.md)), it includes `dosmod.h`, and it talks to the system through `os`.

It is big: `CC.COM` is 855,024 bytes. That is why it behaves a little differently from the other commands.

## Where it lives

- The compiler is `C:\CC\CC.COM` on the cartridge, and `C:\DOS\CC.BAT` starts it, so typing `CC` works from anywhere on the path.
- The headers are on the cartridge too, in `C:\INC`: `DOSMOD.H`, `DOSAPI.H` and a small C library (below).
- Some sample sources are in `C:\CC`: `HELLO.C`, `CLS.C`, `VER.C`, `TABLES.C`, `API.C`, `LIBTEST.C`, `OBJMAIN.C` and `OBJUTIL.C`. They are on the cartridge, which is read-only.
- **It does not fit on a word-addressed volume**, so `SETUP` does not install it and it is not on `B:`. It runs from the cartridge, which is why it is always there, and it writes its output to your card: a **byte-addressed** volume (`MEM2:`, [chapter 14](14-byte-addressing-and-spacesave.md)).

Because the cartridge cannot be written, compiling a sample *in place* fails, and says so:

```text
MEM2:\>cc c:\cc\hello.c
Read-only device
CC: no output written
```

The output goes next to the first source, so either copy the source first (`COPY C:\CC\HELLO.C MEM2:`) or say where the output goes with `-o`:

```text
MEM2:\>cc -o hi.com c:\cc\hello.c
251 words, 17 code and 15 data relocations -> _CCTMP.COM
HI.COM written
MEM2:\>hi
Hello from a loadable program!
Your arguments: []
  MEM: ready
  RAM: ready
  CART: ready
  MEM2: ready
```

## The first compile

Your `LINES.C` of chapter 21, again, to look at the cost:

```text
MEM2:\>cc lines.c
156 words, 9 code and 10 data relocations -> _CCTMP.COM
LINES.COM written
MEM2:\>lines hello.bas
3 lines, 67 characters
```

It takes a few seconds, and **every** compile starts by loading the 855,024-byte compiler: about 3 seconds before it does any work. A small program takes about 5 seconds in all (the figures measured for it, `CC HELLO.C` 4.8 s and a 300-line program 6.6 s, were taken on a slightly smaller build of the compiler). The first line, `156 words ...`, is the assembler reporting; the second says the file is written.

## The options

```text
usage: CC [-o FILE] [-c] [-S] [-I DIR] [-D NAME[=VAL]] [-d] [-a N] [-v] [-k] FILE.C [FILE.C|FILE.V32O ...]
```

| option | does |
|---|---|
| `-o FILE` | name the output (default: the first source's name with `.COM`, in the source's directory) |
| `-c` | compile each source to `FILE.V32O` and stop |
| `-S` | also keep the assembly, `FILE.ASM` |
| `-I DIR` | add an include directory (repeatable) |
| `-D NAME[=VAL]` | define a macro (repeatable) |
| `-d` | build a driver (`.SYS`) rather than a program |
| `-a N` | the API version the module asks for |
| `-v` | name the stages, with their time and the memory used |
| `-k` | keep the temporary files |

Running `CC` with no file prints this list.

`-v` is how you see where the time goes. For `LINES.C` (the memory figures of the compiler's own report are cut here):

```text
MEM2:\>cc -v lines.c
CC: compiling with 1625610 words of heap
...
CC: compile: 76 frames (1.2 s)
CC: write .ASM: 1 frames (0.0 s)
CC: heap high-water mark 177679 words
CC: ASM -p -o _CCTMP.COM _CCTMP.ASM
156 words, 9 code and 10 data relocations -> _CCTMP.COM
CC: assemble: 41 frames (0.6 s)
LINES.COM written
```

Of the roughly five seconds, 1.2 are the compiler and 0.6 the assembler; the rest is loading the two.

## When the source is wrong

A compile error stops the run, writes **nothing** (a `LINES.COM` you already have is left alone), and sets the errorlevel to 1, so a batch file can test it:

```text
MEM2:\>cc bad.c
bad.c:5:5: fatal error: expected ';'
v32cc: error: compilation terminated
CC: no output written
```

(`BAD.C` had `os->puts("hi\n")` with no semicolon on line 4; the error is reported at the start of the next statement, line 5, column 5. That is how C compilers report a missing semicolon: look at the line *above* the one named.)

## The small C library

Chapter 21's module used only `os->`. For most programs that is clumsy, so `C:\INC` has a small C library as headers, plain C, every function `static` so that what you do not call costs nothing:

| header | gives |
|---|---|
| `<stdio.h>` | `printf` `sprintf` `snprintf` `puts` `putchar` `fopen` `fclose` `fgetc` `fgets` `fputc` `fputs` `fread` `fwrite` `remove` `rename` `perror` and friends |
| `<string.h>` | `mem*` and `str*` (`strlen`, `strcmp`, `strstr` ...) |
| `<ctype.h>` | `isalpha`, `toupper` ... |
| `<stdlib.h>` | `malloc` `free` `calloc` `realloc` `atoi` `strtol` `abs` `rand` `qsort` `bsearch` |
| `<assert.h>`, `<stdarg.h>`, `<stddef.h>`, `<limits.h>`, `<stdbool.h>`, `<stdint.h>` | the usual |

`printf` knows `%d %i %u %x %X %o %c %s %p %%`, flags, width and precision, but **no `%f`**. Output goes through `os->putc`, so it follows `>` and `|`; `getchar` and `fgets` read the keyboard, or the redirected input when the program was started with `<` or after a `|` (so `UPPER`, the filter of [chapter 29](29-labs.md), is a few lines).

`LINES` again, written the way a C programmer would:

```c
/* LINES2.C -- the same, with the small C library of C:\INC */
#include "dosmod.h"
#include <stdio.h>

void main(void)
{
    FILE *f;
    int c, lines = 0, chars = 0;

    f = fopen(os->args, "r");
    if (f == 0) {
        printf("cannot open %s\n", os->args);
        os->set_errorlevel(1);
        return;
    }
    while ((c = fgetc(f)) != EOF) {
        chars++;
        if (c == '\n')
            lines++;
    }
    fclose(f);
    printf("%d lines, %d characters\n", lines, chars);
}
```

```text
MEM2:\>cc lines2.c
2179 words, 194 code and 18 data relocations -> _CCTMP.COM
LINES2.COM written
MEM2:\>lines2 guess.bas
14 lines, 314 characters
```

The price is size: `LINES2.COM` is 9,600 bytes against `LINES.COM`'s 736, because the `printf` and `fopen` code are now in your program. The header's code is only what you call, but `printf` is large. When a program has to be small, write it with `os->` as chapter 21 did.

## Several files: objects

A big program is several files. `CC -c` compiles one to an **object**, which `CC` can link into another:

```text
MEM2:\>copy c:\cc\obj*.c .
OBJMAIN.C
OBJUTIL.C
2 file(s) copied
MEM2:\>cc -c objutil.c
objutil.V32O written
MEM2:\>cc objmain.c objutil.v32o
210 words, 11 code and 9 data relocations -> _CCTMP.COM
OBJMAIN.COM written
MEM2:\>objmain
LINKED FROM AN OBJECT
40 2
```

`OBJMAIN.C` declares `extern int counter;` and two functions that `OBJUTIL.C` defines; the object carries them. The same result comes from `CC OBJMAIN.C OBJUTIL.C`: naming several sources links them in one run. Objects save the compiling of the part that does not change: with a big `UTIL.C` and a small `MAIN.C` you compile `UTIL.C` once.

## Looking at what it wrote

`-S` keeps the assembly. It is the language of chapters 19 and 20, written by the compiler:

```text
MEM2:\>cc -S lines.c
MEM2:\>dir lines.*
LINES.ASM               1,859 bytes
LINES.C                   501 bytes
LINES.COM                 736 bytes
```

`TYPE LINES.ASM | MORE` and find the `fopen` call. It has the four-line shape of chapter 20, with names the compiler chose. That is the best way to learn what a C line costs, and where a hand-written version would be shorter.

## What it cannot do

- **No hosted library.** `printf` and `fopen` are the small headers above, not the full C library; `scanf`, `exit`, `abort` and floating-point are not there. A program ends by returning from `main`.
- **Files:** read or write, no append, no seek.
- **No optimizer**, and no archives made on the console (objects work).
- **No boot images** from the console (`-b` is not offered).
- **Not on a word-addressed volume**, and not installed by `SETUP`; see [Where it lives](#where-it-lives).
- **It is slow to start**: 3 seconds before the first line of your program is looked at.
- **Memory:** a small program uses about 190,000 words while it compiles, a 300-line one about 470,000; the compiler gives it back before it runs the assembler.

The language itself is all of v32cc's C; the limits above are about libraries and tools, not the language.

> [!NOTE]
> **Maintainers:** `CC` output is checked against the host `v32cc` build: a test compiles the sample programs on the console and on the host and compares them (`tests/ccdiff.sh`, and the scripted session 15). They are byte-identical.

## Try it

1. **Everyone.** Copy `C:\CC\HELLO.C` to your card, compile it, run it. Then run `CC C:\CC\HELLO.C` and read the error.
2. **Programmers.** Compile `LINES.C` with `-v`. What does it say about the stages and the memory?
3. **Programmers.** Write `ECHO2.C`: print the command-line arguments with `printf`, reversed. Compile it and run it with `|` into `SORT`.
4. **Programmers.** Split a program into `MAIN.C` and `UTIL.C`: compile `UTIL.C` with `-c`, then build `MAIN`. Change `MAIN.C` and build again. Which compile do you skip?
5. **Students.** Compare `LINES.COM` (736 bytes) with `LINES2.COM` (9,600). Use `-S` to find where the extra words come from.
6. **Students.** A compile error is on line N, but the missing `;` is on line N-1. Why does the compiler not complain sooner?
7. **Advanced.** Write a driver as C (`CC -d`) that does nothing but register itself; read `mod/byteaddr.c` for the shape. How would you test that it loaded?

Next: [ZM: Zork and the Z-machine](27-zm-zork-and-the-z-machine.md).

---

← [21. Modules and the system API](21-modules-and-the-system-api.md) · [Index](README.md) · [23. Games: the screen, the pads and the frame](23-games-the-screen-the-pads-and-the-frame.md) →
