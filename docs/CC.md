# CC.COM -- a C compiler on the V32DOS console

Status: **working** (2026-11-15, API 19).  Every claim under *What works*
is checked by a test named there.

`CC  HELLO.C`  compiles  a  module-style   C  file  (no  libc,  `#include
"dosmod.h"`, the  `os` table) with  v32cc, assembles it with  ASM.COM and
writes `HELLO.COM`, which runs by typing `HELLO`.

## Measurements

All  figures  were  taken  on 2026-11-12  from  the  20261109  bootstrap.
The  console  runs 15,000,000  instructions  per  second, one  cycle  per
instruction,  60  frames per  second  =  250,000 instructions  per  frame
(`toolchain/src/v32sim/docs/agents/VIRCON32.md`). Instruction counts come
from  `v32sim  --profile-out`  (cartridge  addresses  only;  a  measuring
harness's own ~28  M instructions removed). These runs  have no operating
system under the compiler (memory-file stdio); the DOS file calls and the
loading of CC.COM add to them: see *Measured on V32DOS*.

### Compile time and heap, all-in-one v32cc, flags of `v32mod` variant A

| module | source lines / bytes | instructions | seconds @ 15 MHz | frames | output words | heap touched (K words) |
|---|---|---|---|---|---|---|
| cls | 12 / 440 | 11.97 M | 0.80 | 48 | 450 | 153 |
| echo | 14 / 515 | 12.15 M | 0.81 | 49 | 701 | 157 |
| ver | 21 / 934 | 14.34 M | 0.96 | 57 | 2,905 | 176 |
| hello | 37 / 1,275 | 13.76 M | 0.92 | 55 | 2,632 | 179 |
| find | 160 / 4,372 | 19.88 M | 1.33 | 80 | 10,180 | 256 |
| copy | 170 / 4,841 | 21.74 M | 1.45 | 87 | 12,606 | 306 |
| dir | 305 / 8,734 | 30.31 M | 2.02 | 121 | 23,920 | 411 |

The object each run wrote was  byte-identical to the host `v32cc`'s (7 of
7).

* **A fixed cost of about 11-12 M instructions (0.8 s)** is the preprocessing of the two module headers (`dosmod.h` + `dosapi.h`, 34,083
  bytes) and the parsing of their declarations. Source size adds roughly 60 K instructions per line on top.
* Stages (`v32cpp | v32cc1 | v32ld`): hello 11.84 / 6.13 / 1.30 M instructions; copy 14.26 / 12.81 / 4.82 M; dir 16.91 / 20.70 / 8.52 M
  (46.1 M in all, against 30.3 M all-in-one). Peak heap per stage for dir: 68 K / 184 K / 86 K words, against 411 K for the all-in-one.
  The preprocessor dominates small modules, `v32cc1` large ones.
* Images, words (with libc): all-in-one `v32cc` 160,002; `v32cpp` 56,806; `v32cc1` 111,700; `v32ld` 79,250. (`docs/MEMORY.md` of v32cc says 94.6 K
  for `v32cc1`: that was the figure for v32nix, a different libc flavour.) `ASM.COM` is 23,879.
* There is no console build of the real `v32as` (a flex/bison host tool). The assembler step on the console is `ASM.COM` (0.5 s for hello, 0.9 s for dir, below).

### Space

| item | bytes (= words on a word-addressed volume) | SPACESAVE-packed words |
|---|---|---|
| `dosapi.h` + `dosmod.h` (all a module needs) | 34,083 | 7,072 |
| stock headers `toolchain/inc` (22 files) | 115,570 | 19,784 |
| hosted headers `inc/hosted` (48 files) | 82,685 | 14,904 |
| `libc.v32a` | 181,205 | 70,704 |
| libc sources | 250,340 | 46,552 |
| v32cc all-in-one as a module image | 160,002 | 53,984 |
| `ASM.COM` | 23,879 | 8,976 |

Volumes:  a plain  card  volume  has 245,760  words;  a partitioned  card
241,576 words in up to 8  volumes; a byte-addressed card volume 1,034,656
bytes. The  BIOS ROM  window is  393,216 words,  201,616 used  (the build
refuses  above 90%).  `bin/V32DOS.v32` is  3,543,968 bytes;  `C:` has  no
limit other than the cartridge. (Not measured: a "64 K-word stock volume"
has no definition  in the sources; real SPACESAVE volumes  cannot be made
by `v32mem`, so the packed column is the `ss_core.h` algorithm run on the
files, not a mounted volume.)

As files (re-measured 2026-12-06 on the 20261206 bootstrap; the figures above and the load times below are from 2026-11-12, when
CC.COM was smaller): `CC.COM` is **855,024 bytes** (a module file stores a word as 4
bytes; the image is 192,529 words, the data 6,273, with 18,960 code and
2,258 data relocations). A word-addressed  volume stores a byte per word,
so **CC.COM  does not  fit a word-addressed  card volume**  (245,760). It
fits a byte-addressed one (1,034,656  bytes) only with little to spare: CC.COM + `ASM.COM` (108,892)
+ the two headers (34,083) = 998,000  bytes, about 36 K bytes left for sources
and programs. Packed with the SPACESAVE  algorithm the three are smaller (an estimate, not a mounted volume). It  does not fit the
BIOS ROM  window either: with  CC.COM the ROM  volume came to  388,506 of
393,216 words (the build refuses above 90%); without, 204,898.

### The heap and the module limit

A module's image  and data are `malloc`ed by  the loader (`src/loader.c`)
from the libc  heap, 1 M to 4  M-256 K words (about 2.88  M words; V32DOS
never calls `v32_set_heap`). **The loader  refused any module over 65,536
words** (image  and data),  and `ASM.COM`  the same  for what  it writes;
v32cc is 160 K  words, so the limit had to go  (API 19: `MOD_MAX_WORDS` =
524,288; the format is unchanged).

### ASM.COM against v32cc output (before this work)

`ASM.COM` accepted **none**  of v32cc's output (9 of  9 modules rejected:
`hello  ver  cls   echo  find  copy  dir  sort  more`).   It  lacked,  by
occurrence: `.local` labels (585),  `label+N` operands such as `[_os+N]`,
`%ifndef`/`%endif` (21), the `datasym`  directive and the `__data_base+N`
data-relocation   marker   (281),   and  the   `__v32mod_end`   sentinel.
`--asm-syntax=standard` cannot be used with `--pic-data`.

## Decision (2026-11-12)

**Problem 1,  the libc.** CC.COM is  the *whole hosted v32cc  linked with
the hosted libc,  as one position-independent module*, plus  a small glue
file (`mod/cc.c`). The rejected options:

* (a) a small module libc over the `os` table: unnecessary. The hosted libc already has the three hooks a module needs (`v32_set_stdout`,
  `v32_set_store`, `v32_set_heap`), its state lives in the module's own data (nothing is shared with the kernel, which was the reason a module
  could not link a libc), and the compiler is proven on the bare console against it (`selfhost.py`: byte-identical objects). A second libc to
  write and keep equal to the first buys nothing and would be a silent source of differences.
* (b) a cartridge-style program: V32DOS cannot start one, and it is not needed.
* (c) a smaller front end: not needed; the measured cost of the full one is 12-30 M instructions per module.

**Memory and  time.** All-in-one, not stages:  411 K words of  heap for a
300-line module against 2.88 M available, and 35% fewer instructions than
the pipeline.  The stages would add  files on disk and  nothing else. The
glue gives the compiler  a block of the heap and  frees it before running
the assembler (which needs about 1.2 M words).

**Problem  4,  the   back  end.**  The  compiler   writes  assembly  text
(`--pic-data`,  enhanced  syntax);  `ASM.COM`  is  extended  to  read  it
(`.local` labels,  `label+N`, `%ifndef`, `datasym`,  `__data_base+N`, the
end sentinel)  and to write the  same module as `v32mod`  (byte for byte;
`tests/asmdiff.sh` proves it for every module  of the tree plus a program
with pointer tables, function pointers,  a `switch` and string literals).
`CC.COM` runs it  through a new API 19  call, `os->exec(line)`. Rejected:
building the assembler into CC.COM  (two copies, name clashes between two
programs'  globals,  two places  to  fix)  and  teaching v32cc  to  write
relocations (an upstream change).

**Problem 5, linking.**  A module is one program: `CC`  takes one or more
`.C` files and links them into  one `.COM` (or `.SYS`, `-d`) with v32cc's
own link step: no libc, no archives,  no `-c`, no objects on disk. Tested
with two files (session 14).

**Problem 3,  where the  files live.**  On the  cartridge, baked  in like
the  modules (`mod/ccfiles.h`,  `make cc`):  `C:\CC\CC.COM`, the  samples
`C:\CC\*.C`, the headers `C:\INC\DOSMOD.H` and `DOSAPI.H`, and a one-line
`C:\DOS\CC.BAT` (`@C:\CC\CC.COM %*`)  so that `CC` is found  on the PATH.
CC.COM is **not**  in `C:\DOS`: with it there,  `COPY C:\DOS\*.COM MEM2:`
ended in "Disk full" and `SETUP /R`  no longer fitted a 1 M-word RAM disk
(sessions 4 and 11 showed both). For the same reason it is not wired into
`SETUP` or `FORMAT /S`, and it is  not in V32BIOS's `B:` (it does not fit
the window). The  cartridge grows from 3.54 MB to  7.39 MB. V32DOS always
runs with  its cartridge in, so  `C:` is always there;  whoever wants the
compiler on a card copies `C:\CC` to a byte-addressed volume by hand.
When the kernel inside V32BIOS runs (boot from the card with a cartridge in), `C:` is the volume at the end of the
cartridge (docs/BOOT.md): `CC`, `V32AS` and the headers work there too.

**Kernel changes (API  19).** `os->exec(line)`: run a command  line as if
typed, return its  errorlevel (the caller's arguments  and errorlevel are
kept). `MOD_MAX_WORDS` = 524,288  replaces the loader's 65,536-word limit
on a module's  image and data. The module format,  magic and checksum are
unchanged; every module is re-stamped 19, `DOSAPI_MIN_VERSION` stays 15.

**Upstream.** Nothing in v32cc, v32as, v32sim or v32opt is changed and no
upstream request is needed: CC.COM  is built by `mod/buildcc.sh` from the
bootstrap's unmodified `toolchain/src/v32cc/src/*.c` and `libc.v32a`. The
glue (`mod/cc.c`) renames the compiler's `main` with `-Dmain=v32cc_main`,
connects  stdout, the  file store  and the  heap through  the libc's  own
hooks,  and replaces  `exit`/`abort` with  a  `longjmp` back  to its  own
`main`. `tools/v32mod.c` gained `-A file.asm` to pack such a program (the
data size  comes from the `.sym`  file, since no sentinel  can follow the
library's globals).

## Measured on V32DOS

Stock BIOS,  cartridge build of  2026-11-15, sources on  a word-addressed
card, frames from `os->ticks()` (60 a  second; a frame is at most 250,000
instructions):

| command | frames | seconds |
|---|---|---|
| `CC` alone (load CC.COM from the cartridge, print the usage) | 173 | 2.9 |
| `CC CLS.C` (12 lines) | 276 | 4.6 |
| `CC HELLO.C` (37 lines) | 287 | 4.8 |
| `CC DIR.C` (305 lines) | 393 | 6.6 |

Inside those,  from `CC  -v`: hello  compiles in 79  frames (1.3  s), its
assembly is written in 1, `ASM` takes 32 (0.5 s); dir 148 (2.4 s), 11 and
57 (0.9 s). **Loading the compiler is  the largest single cost of a small
compile** (about  60%): the  cartridge's copy is  unpacked from  its text
form and then read by the loader  a byte at a time. From a byte-addressed
card the load measured 229 frames (3.8 s). Heap: CC takes one block (1.78
M words here) for the compiler; the high-water mark inside it was 188,518
words for hello and 466,716 for dir. It is given back before `ASM` runs.

## The C library for CC programs (round 11)

C:\INC holds a small C library as headers (`mod/inc/*.h` on the host: `-I mod/inc`), plain C, every function `static` so what a program
does not call is dropped: **STDIO.H** (`printf fprintf sprintf snprintf vprintf vfprintf vsprintf vsnprintf puts putchar fputs fputc fgets fgetc
getchar ungetc fopen fclose fread fwrite feof ferror fflush remove rename perror`; `%d %i %u %x %X %o %c %s %p %%`, flags `- 0 + space #`, width,
precision, `*`; no `%f`), **STRING.H** (`mem*`, `str*` incl. `strstr strpbrk strspn strcspn strcasecmp`), **CTYPE.H**, **STDLIB.H** (`malloc free
calloc realloc` over `os->malloc` with a size word, `atoi strtol strtoul abs rand srand qsort bsearch`), **ASSERT.H**, and the compiler's own
STDARG/STDDEF/LIMITS/STDBOOL/STDINT. Output goes through `os->putc`, so it follows `>` and `|`; files are V32DOS's (read or write, no append, no
seek); stdin is the keyboard or the redirected input. A program ends by returning from `main()` (no `exit`, `abort`, `scanf`, floating point).
`examples/libtest.c` (`C:\CC\LIBTEST.C`) uses all of it; it is byte-identical to the host build (`tests/ccdiff.sh`) and session 15 runs it.

**Separate compilation**: `CC -c UTIL.C` writes `UTIL.V32O` (v32cc's object format, no data layout yet); `CC MAIN.C UTIL.V32O` or `CC MAIN.V32O UTIL.V32O`
links them. A link with objects adds `int __v32mod_end;` as a unit of its own (`_CCEND.C`), linked last, instead of appending it to the last source.
The result is the same as the all-in-one build (checked on the host: the assembly is identical). Several `dosmod.h` includes define `os` more than
once: the linker merges them. Archives (`.V32A`) are passed through to v32cc; none is made on the console.

**Hosted ISO programs (`--hosted`, `libc.v32a`) are not done.** What it would take: the 264 K-word library and the hosted headers on a volume; a runtime
unit (CC.COM's own glue: heap, `v32_set_store`, exit by `longjmp`) linked into every program; and ASM learning the data size from the `.sym` file
(the library's globals follow the program's, so no sentinel can be last: `tools/v32mod.c -A` does this on the PC). Compile and link of a program with
`printf` would also pull in the stdio/format code of the library on top of CC's 188 K-466 K words of heap. Not attempted in this round.

## What works

* `CC HELLO.C` then `HELLO`; `-o`, `-S`; one or several sources (`tests/session14.txt`, goldens for the stock BIOS and V32BIOS).
  `-I`, `-D` and `-v` were tried by hand on the console and work; they are not in a session.
* V32DOS's own modules built on the console are **byte-identical** to the host's `v32mod` builds: hello, ver, cls, echo, find, dir,
  plus `tests/reloc.c` (initialised pointer tables, function pointers, a `switch`, string literals, static data) and `examples/api.c`
  (`tests/ccdiff.sh`, 8 of 8).
* `ASM.COM` writes the same module as `v32mod` for all 36 modules of the tree, itself, BASIC and ZM included, and sets errorlevel 1
  and writes nothing on an error (`tests/asmdiff.sh`, 39 of 39).
* A compile error prints v32cc's message, sets errorlevel 1, writes nothing and leaves an existing `.COM` alone (session 14).
* Sessions 1-13 pass unchanged except for one line of their goldens: `CART: ... 50 file(s)` is now `61 file(s)` (round 11: more files, see COMMAND.md; the figure is in the goldens).
* Round 11: the C library headers, `CC -c` and objects (`tests/session15.txt`), `examples/libtest.c` byte-identical to the host build (`tests/ccdiff.sh`, 9 of 9).

## What does not work, and where the line is

* **No hosted ISO library.** `CC` builds modules: `#include "dosmod.h"`, everything through `os`. Since round 11 `<stdio.h>`, `<string.h>`,
  `<ctype.h>`, `<stdlib.h>` are small header-only versions (above); the real hosted headers and `libc.v32a`, 264 K words, are not on the cartridge,
  and a module cannot share the kernel's libc. The language itself is all of v32cc's C.
* No archives made on the console (`-c` and objects work since round 11); no optimizer (`v32opt` is a host tool); the boot-image kind (`-b`) is not offered.
* CC.COM cannot be copied to a word-addressed volume, is not installed by `SETUP`, and is not on `B:`.
* Loading takes 2.9 s every time. The fix is in the loader (read a module file straight into its image in blocks, without the
  855 K-word temporary); it was measured, not done.
* A source file is read whole into memory, and the include path is searched by trying to open each candidate.
* `ASM` prints its own summary line (`N words ... -> _CCTMP.COM`) before CC's `FILE.COM written`.
* Not tested: `-a` and `-k`, `-d` drivers built on the console and run, sources on a SPACESAVE volume, a source too big for the heap.

## Independent check (2026-11-15)

A  fresh agent  that wrote  none  of this  unpacked the  archive and  the
bootstrap  in  an  empty  directory  and  ran:  `make  bootstrap`,  `make
full`  (clean;  nothing under  `toolchain/`  is  written by  the  build),
`tests/run.sh` 14/14  with the stock  BIOS and 14/14 with  V32BIOS, `make
opt` (the optimized cart  fails sessions 4, 8 and 11  with the stock BIOS
and  4  and  8  with  V32BIOS,  the  same  column-width  and  BASIC-break
differences as before this work, nothing else), `tests/asmdiff.sh` 39/39,
`tests/ccdiff.sh` 8/8. It compared the  goldens of sessions 1-13 with the
original archive: the one `61 file(s)`  line, 224 times, nothing else. It
recomputed `34` for `tables` by hand.

It found five things in the code.  Four are fixed and the suites were run
again afterwards:  paths near  the 63-character  limit overran  CC's name
buffers by  up to 10 characters;  `os->exec` did not check  the length of
its line; `os->exec`  did not put back the caller's  Ctrl-C flag and pump
hook; `ASM`  ignored a failed  write, so on a  full volume CC  could have
replaced  a good  `.COM` with  a  cut one  (ASM now  deletes the  partial
file  and  sets errorlevel  1).  The  fifth  is  left and  documented  in
`mod/dosapi.h`: a  program whose own  output is  piped must not  `exec` a
line with a pipe.  The full-volume path of ASM is not  covered by a test.
It also noted that session 14 cannot tell the compiled `VER.COM` from the
built-in `VER` (same output)  and never runs `CLS.COM`; `tests/ccdiff.sh`
covers both by content.

## The decision to revisit

CC.COM is baked into every cartridge and doubles it (3.5 to 7.4 MB) for a
tool many  users will not  run. The  alternative is a  separate cartridge
build (`make cart  CC=0`) or a host-disk/card-only compiler;  it was kept
in because the definition of done wants `CC HELLO.C` to work on a running
V32DOS and the test card cannot hold the compiler.
