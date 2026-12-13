# Building and looking after V32DOS

This guide takes you from a  bare Linux machine to a working `V32DOS.v32`
cartridge and `V32BIOS.v32` BIOS, explaining  what each step does and why
it is there, and then shows how to add files to and remove files from the
two read-only  volumes that are  baked into those ROMs:  `C:` (**CART:**,
inside the cartridge) and `B:` (**BIOS:**, inside V32BIOS).

You   do  not   have   to  read   it   in  order.   If   you  only   want
to  build:   [section  3](#3-step-by-step-the-tool-chain)   and  [section
4](#4-step-by-step-v32dos).  If  you want  to  change  what is  *on*  the
disks: [section 6](#6-the-two-read-only-volumes-c-and-b).  Section 9 is a
checklist for  keeping the project  healthy, and section 10  explains the
words.

Contents:
1. [The big picture](#1-the-big-picture) · 2. [What you need](#2-what-you-need) · 3. [The tool chain](#3-step-by-step-the-tool-chain) ·
4. [Building V32DOS](#4-step-by-step-v32dos) · 5. [Running it](#5-putting-it-in-the-emulator) · 6. [The `C:` and `B:` volumes](#6-the-two-read-only-volumes-c-and-b) ·
7. [Card images from the host](#7-memory-card-images-from-the-host) · 8. [Tests](#8-tests) · 9. [Care and feeding](#9-care-and-feeding) · 10. [Glossary](#10-glossary)

---

## 1. The big picture

### What a Vircon32 cartridge is

A Vircon32  is a  *fantasy console*:  a made-up  computer with  a precise
specification, run by an emulator (or by real hardware). Its CPU works in
**32-bit  words**, not  bytes: address  100  is the  hundredth *word*.  A
cartridge  is one  file (`.v32`)  holding three  things: the  **program**
(machine code and  constant data, in words),  the **textures** (pictures)
and the **sounds**. On power-on the console runs a **BIOS** (a program in
its own ROM), which then starts the cartridge. That is the whole stage on
which V32DOS performs.

Two consequences shape everything below:

* A cartridge is **read-only** and is **one program**. A DOS needs files, so V32DOS builds its own file system out of the memory
  card (`MEM:`), RAM (`RAM:`) and, for the install disk, *tables baked into the program* (`C:`).
* The CPU can run code from RAM as easily as from ROM. So commands do not have to be part of the one program: they can be
  **modules** (code in a file, loaded into RAM when you type the command). The cartridge carries the modules as data.

### The pipeline

Every program  here, V32DOS,  V32BIOS and each  module, goes  through the
same three steps:

    foo.c ──v32cc──▶ foo.asm ──v32as──▶ foo.vbin ──packrom──▶ foo.v32
          compiler          assembler          (+ textures, sounds)   the cartridge file

* **v32cc** translates C into the console's assembly language (text, one instruction per line).
* **v32as** turns that into **VBIN**: the machine code as a file of words.
* **packrom** wraps a VBIN, the converted textures (`.vtex`) and sounds (`.vsnd`) in a cartridge file. The textures and sounds
  are first converted from PNG and WAV by `png2vircon` and `wav2vircon`. Because several steps are involved, V32DOS lets
  `v32as` write a *ROM definition* (`--rom-xml`, from the `%title`, `%version`, `%sound` and `%texture` lines of `assets/resources.inc` and `bios/assets/resources.inc`) that names the pieces, and `tools/mkrom.sh` converts the resources and calls `packrom`.

### What gets built

    tool chain (toolchain/)  ◀── make bootstrap          v32cc, v32as, v32ld, packrom, v32sim, ...
          │
          ├─ host tools (bin/)                            v32mem, v32frag, v32mod, v32pack, v32rom, v32link (ordinary host programs)
          ├─ modules (obj/mod/*.COM, *.SYS)  ──┐          one C file each: DIR, COPY, BASIC, ASM, ...
          │                                    ▼
          │               mod/modfiles.h  (all modules as text, for the cartridge to include)
          ├─ bin/V32DOS.v32   the cartridge:   V32DOS.c + src/*.c + modfiles.h  ⇒ kernel with C: inside
          └─ bin/V32BIOS.v32  the BIOS:        V32BIOS.c + ROM volume (B:) + a second copy of the V32DOS kernel
                                               (without modules: B: carries them as files)

---

## 2. What you need

A Linux box (or WSL). The packages, and the reason for each:

| needed | why |
|--------|-----|
| `cc`/`gcc` and `g++` (C++17) | the tool chain is C and C++ source; `g++` builds the official Vircon32 tools (`packrom`, `png2vircon`, and the stock-core runners `v32orun`/`v32peek`/`v32shot`) |
| `make` | runs the recipes in `Makefile`s |
| `python3` | the regression tests, `bios/tools/stageromvol.py`, and a stand-in for `wav2vircon` |
| `libpng-dev` | `png2vircon` reads PNG textures |
| `libreadline-dev` | `v32sim`, the debugger and test runner, has a command line |
| a v32sim checkout *(optional)* | v32sim is in the bootstrap archive; `V32SIM_HOME=/path/to/v32sim` makes `make bootstrap` use a live checkout instead |
| SDL2 *(optional)* | only the real `wav2vircon` needs it; without it a Python version is installed. Same output |
| `flex`, `bison` *(not needed)* | `v32as` and `v32sim` are written with them, but the bootstrap archive carries v32as's and v32sim's generated C (`gen/`). You need them only to re-cut the archive from fresh zips |

You        also       need        the       **bootstrap        archive**,
`V32DOS-bootstrap-YYYYMMDD.tar.gz`  (about  4  MB): the  sources  of  the
tool chain  (`v32cc`, `v32as`,  the official
`v32sim`, `ComputerSoftware`, `v32opt`), with  no binaries (v32c++ is not in it: V32DOS does not need it).   The
sandbox  where  V32DOS is  developed  is  thrown away  between  sessions,
so  the   tool  chain  is  rebuilt   from  this  one  file   every  time.
[docs/BOOTSTRAP.md](docs/BOOTSTRAP.md) describes what is in it and how it
is cut.

---

## 3. Step by step: the tool chain

### 3.1 Unpack and bootstrap

```
    unzip V32DOS-project-YYYYMMDD.zip -d V32DOS # (or clone the V32DOS repository)
	cd V32DOS
    # optional: V32SIM_HOME=/path/to/v32sim  uses a live v32sim checkout instead of the archive's
    make bootstrap BOOT=bootstrap/V32DOS-bootstrap-YYYYMMDD.tar.gz
```

This runs `tools/bootstrap.sh`, about a minute and a half. In order, it:

1. **Unpacks the sources** into `toolchain/src/`, and stops if `v32cc`, `v32as` or `ComputerSoftware` is missing (or has no `src/v32sim` and `V32SIM_HOME` is not set; a `V32SIM_HOME` that is not a v32sim checkout is an error).
   (`COMPUTERSOFTWARE=/path/to/a/checkout` uses that instead of the archive's.)
2. **Builds v32cc** (`make` in `toolchain/src/v32cc`). That produces the compiler `bin/v32cc` and the **C library** as archives
   (`bin/lib/libc.v32a` and friends: `string.h`, `stdio.h`, `malloc`, the 80×24 text terminal, curses, ...). The compiler is then copied into
   `toolchain/bin/`, and `toolchain/inc` and `toolchain/lib` are symbolic links back to the source tree, because v32cc finds its
   headers and library *relative to where its executable is*.
3. **Builds v32opt**, the optional assembly optimizer. If it fails the build goes on without it.
4. **Builds v32as and v32ld**, the assembler and linker.
5. **Builds v32sim** from `toolchain/src/v32sim` (its `tools/build-nogen.sh`; `V32SIM_HOME`, when set, is built instead), and links `toolchain/v32sim` to the one used.
6. **Builds the official tools** with v32sim's `tools/oracle/build.sh` (`packrom`, `wav2vircon` where SDL2 is, `v32orun` with its `v32peek`/`v32shot`/`v32run`/`v32prof` wrappers, and `StandardBios.v32`,
   the stock BIOS the tests use) and `png2vircon`. These are C++ and come from Vircon32's own `ComputerSoftware`.
7. **Installs `wav2vircon`** (the Python stand-in, if SDL2 was not found).

The  result  is `toolchain/bin/`,  with  everything  on the  list  above.
Nothing is installed outside the project directory.

### 3.2 Put the tools on the PATH

```
    . tools/env.sh
```

(note  the dot:  the  file must  be  *sourced*, not  run,  or it  changes
nothing.) It sets:

| variable | value | used by |
|----------|-------|---------|
| `PATH` | `toolchain/bin` in front | every `make` recipe calls `v32cc`, `v32as`, `packrom`, ... by bare name |
| `V32DOS_ROOT`, `V32DOS_TOOLCHAIN` | the project, and `toolchain/` (override the second to share one tool chain between projects) | scripts |
| `V32DOS_BIOS` | `toolchain/bin/StandardBios.v32` | `tests/run.sh`, which needs *some* BIOS to start a cartridge |
| `V32SIM_HOME` | *(unset: the bundled v32sim, `toolchain/v32sim`)* optional override: a live v32sim checkout | `tools/bootstrap.sh`, `tools/simtools.sh`: which v32sim's `tools/` are used |

You must  source it again  in every  new shell. Check:  `v32cc --version`
prints `v32cc 2026....`.

### 3.3 Using a newer v32cc

`toolchain/src/v32cc` is  simply the contents of  the `v32cc-project.zip`
in  the   archive.  To   use  a  newer   compiler,  re-cut   the  archive
(`tools/make-bootstrap.sh   --from    OLD.tar.gz   DIR-WITH-THE-NEW-ZIP`,
[docs/BOOTSTRAP.md](docs/BOOTSTRAP.md)) and  run `make  bootstrap` again.
The `Makefile`s ask the compiler what it  can do (`v32cc --help | grep -e
--rom-xml-ext`, `--emit-hints`, `--no-build-scripts`) and use the options
that  exist, so  they keep  working across  versions. After  any compiler
change, run `make full && sh  tests/run.sh` (section 8). If a build fails
only after the  swap, the compiler is the  first suspect; `docs/V32CC.md`
lists how it differs from the stock tools.

v32cc's  C  library  comes  in   two  *flavours*:  the  one  V32DOS  uses
(`libc.v32a`: text terminal drawn with the console's font, curses on that
terminal, gamepad and on-screen keyboard)  and one for programs hosted by
the v32nix kernel (`libc-v32nix.v32a`: curses through escape sequences on
a tty).  V32DOS builds with `--hosted`  and gets the first;  each part of
the library is linked only if the program uses it.

---

## 4. Step by step: V32DOS

```
    make full
```

builds everything  in about five  seconds. The targets, from  smallest to
largest:

| command | builds | products |
|---------|--------|----------|
| `make tools` | the host programs `tools/*.c` | `bin/v32mem`, `bin/v32frag`, `bin/v32mod`, `bin/v32pack`, `bin/v32rom`, `bin/v32link` |
| `make mods` | the modules | `obj/mod/*.COM`, `*.SYS`, and **`mod/modfiles.h`** |
| `make cart` | the cartridge (needs the modules) | `bin/V32DOS.v32` |
| `make` / `make all` | `cart` and `tools` | |
| `make bios` | V32BIOS, the whole chain | `bin/V32BIOS.v32` |
| `make full` | `all`, then `bios` | all of the above |
| `make opt`, `make bios-opt` | optimized versions through `v32opt` (`OPT=-O3`, `-Os`) | `bin/V32DOSOpt.v32`, `bin/V32BIOSOpt.v32` |
| `make bios-install` | `bios`, then copies it to `$(EMU)/Bios` (`EMU=` the emulator folder) | |
| `make version V=today` | stamps the version everywhere (section 9) | |
| `make clean` / `make bios-clean` | removes build products of V32DOS / of V32BIOS | |

`Make.sh` and `Make.bat`  do the cartridge without  `make` (`Make.bat` is
untested).

**What the build  prints.** One short line per step,  none longer than 80
columns (or than  the terminal, when that  is narrower: `tools/cols.sh`),
so the status is readable at a glance:

```
      HOSTCC  bin/v32mod
      MODS    mod/*.c -> mod/modfiles.h
      SPACESAVE.SYS drv     6033+6773 w    362+166 rel   26280 B
      BASIC.COM     prg   31280+28347 w  3393+1218 rel  143600 B
      CC      V32DOS.c -> obj/V32DOS.asm
      AS      obj/V32DOS.asm
      PACK    bin/V32DOS.v32 (10764404 bytes)
```

A module  row is: file,  kind (`drv`  driver, `prg` program,  `boot` boot
image), image  words + data  words, code  + data relocations,  file size.
`make V=1`  (or `V32DOS_VERBOSE=1`  in the  environment) prints  the full
commands and the  tools' own messages as before, here,  in `bios/` and in
the scripts  they run (`make version  V=...` is the version  target's own
`V`).  Compiler errors  and  warnings are  always shown  in  full, and  a
failing step still ends the build with its exit status.

### 4.1 What `make full` really does

**Step  A. The  host tools.**  `tools/*.c` are  compiled with  the *host*
compiler (`cc`, not  `v32cc`), because they run on your  computer, not on
the console.

**Step  B.  The  modules   (`mod/build.sh`).**  For  each  module  source
`mod/NAME.c` it runs `bin/v32mod`:

* `v32mod` calls  `v32cc --pic-data` (position-independent  *data*: every
  global is addressed  as `__data_base+N`), then `v32as  -r`, which lists
  every word  of the program  that holds  an *address*, tagged  `C` (code
  address) or `D` (data address).

* Those lists are  the module's **relocation tables**. They  are what let
  the loader (`src/loader.c`) copy the module  to *any* free place in RAM
  and  add the  right offset  to  each address.  The result  is a  `.COM`
  (program) or `.SYS`  (driver) file with a header, the  code, the tables
  and a checksum ([docs/MODULES.md](docs/MODULES.md)).

* With `-c name  file.h` it also writes  the file as a  C string literal,
  five printable characters to a 32-bit word (base 85). Why: the compiler
  keeps a plain  string literal in the cartridge's ROM,  whereas an array
  of numbers would be  turned into code that fills it  in at every start.
  Packed, the modules cost about 37,500 words of ROM and no RAM at all.

* `build.sh`  appends all  of these  to **`mod/modfiles.h`**,  and writes
  **`mod/modnone.h`**, the same  names with every size 0  (for the kernel
  inside V32BIOS, which carries no modules).

`modfiles.h` is kept in the source tree on purpose: it lets you build the
cartridge on a machine with no `v32cc`-for-modules step.

The  consequence: *if  you change  a  module, rebuild  it* (`make  mods`;
`make` does when `mod/*.c` is newer than the header).

**Step C. The cartridge.** In `Makefile`  (what `make V=1` shows; a plain
`make` prints `CC`, `AS` and `PACK` lines instead):

```
    v32cc --null 0 --hosted -I . -g --no-build-scripts -o obj/V32DOS.asm V32DOS.c
    cd obj && v32as -g --map V32DOS.asm.debug --rom-xml V32DOS.xml -o V32DOS.vbin V32DOS.asm ../assets/resources.inc
    sh tools/mkrom.sh obj/V32DOS.xml bin/V32DOS.v32 assets/resources.inc
```

* `--null 0`:  V32DOS is written  with `0`  as the null  pointer. v32cc's
  default  (like  the  stock  compiler's) is  `-1`.  The  mismatch  makes
  zero-initialised pointers look valid and  the program crashes at start,
  so every build passes this.

* `--no-build-scripts`: stops v32cc  writing its own `Make.sh`/`Makefile`
  next to the output (V32DOS has hand-written ones).

* `--hosted`:  use  v32cc's  ISO   C  library  (`printf`,  `malloc`,  the
  terminal, the on-screen keyboard).

* `V32DOS.c` `#include`s the sources  in `src/` and `mod/modfiles.h`: the
  *whole kernel is one translation unit*.

* `-g` and `--map`: write the table that maps machine addresses back to C
  source lines, which `v32sim` uses for debugging and for the tests.

* `--rom-xml` (v32as 2026-11-09 and later): `assets/resources.inc` is the
  last source of  the v32as run; its  `%title/%version/%sound` lines give
  the definition,  which already names the  converted files (`tone.vsnd`,
  `hdd.vsnd` beside  it). The C  sources still say  `#sound`/`#title` for
  v32cc's own numbering: keep the two in step.

* `mkrom.sh`  converts  each  resource that  `resources.inc`  lists  with
  `wav2vircon`  /  `png2vircon`  and   runs  `packrom`:  nothing  in  the
  definition  is rewritten.  (`mkrom.sh  ROM.xml OUT`  without the  third
  argument  is  the  older  way,  for  a  definition  written  by  `v32cc
  --rom-xml`; `make bootsim` still uses it.)

**Step  D. The  kernel for  V32BIOS.** `obj/rom/V32DOS.asm`  is the  same
program compiled with `-DV32DOS_ROMHOST`: no modules baked in, because in
the BIOS  they are  files on  `B:\DOS`. It is  only compiled  to assembly
here; it is assembled later, in the BIOS.

**Step E. The BIOS (`bios/Makefile`, run for you by `make bios`).** Three
sub-steps,  in this  order (a  recipe,  not prerequisites,  so `make  -j`
cannot reorder them):

1. **`romvol`**:   `tools/stageromvol.py`  *stages*   the  install   set,
   copying  the  module  files  from   `obj/mod/`,  the  text  files  and
   stubs  from  `src/fs.c` and  `src/cmdtab.c`,  `examples/*.BAS`/`*.ASM`
   and  everything   in  `bios/romvol-extra/`   into  **`bios/romvol/`**.
   Then  `tools/mkromvol.sh`   builds  an   empty  V32DFS   volume  image
   (byte-addressed, so  the install set  is four times  smaller), inserts
   every file of `romvol/` into it  with `v32mem`, and `v32rom` turns the
   image into assembly (`inc/romvol.inc`) that  goes into the BIOS source
   as data.

2. **The   BIOS  itself**:   `v32cc  -b   ...  V32BIOS.c`,   `v32as  -b`,
   `png2vircon`/`wav2vircon` for  its texture  and sound,  `packrom`. The
   `-b` flag makes a BIOS-style program (no cartridge header).

3. **`embed`**:  `tools/embedkernel.sh`   assembles  `obj/rom/V32DOS.asm`
   *after* a block of padding words, the **window** (393,216 words), puts
   the BIOS code  into the padding using `bin/v32link`,  and packs again.
   The window holds the BIOS code *and* the ROM volume; the kernel starts
   right behind it. The script stops with  an error if they use more than
   90 % of  the window, and prints the figures,  for example (`make V=1`)
   `v32link:  BIOS  186761  words  in  a  window  of  393216,  kernel  at
   0x10060000, 457724 words in all (43% of the BIOS ROM)`; a plain `make`
   shows  it  as  `v32link:  BIOS 186761  words,  window  393216,  kernel
   0x10060000, all 457724 (43%)`.

The BIOS  then has  everything it  needs to start  V32DOS by  itself: the
kernel to run, and `B:` to run it from.

---

## 5. Putting it in the emulator

* **Cartridge**: load `bin/V32DOS.v32` with the emulator's cartridge menu.
* **BIOS**: copy `bin/V32BIOS.v32` into the emulator's `Bios` folder (`make bios-install EMU=$HOME/Vircon32/Emulator` does the copy) and select it
  (the stock emulator reads the startup BIOS from `Config-Settings.xml`; [emulator/](emulator/README.md) has a patch that adds a BIOS menu).
* **Memory card**: insert one from the emulator's Memory Card menu. A new, blank card is fine; V32DOS formats it on first use.
* **Keyboard**: a `v32kbd` device on a gamepad port needs the v32io-patched emulator; the default port is 2 (`KBD` changes it).

Then  follow [USAGE.md](USAGE.md).  Do  **not** run  host  tools such  as
`v32mem` on a card file that an  emulator has open: the emulator does not
notice outside changes and will write its own copy over yours.

---

## 6. The two read-only volumes: `C:` and `B:`

Both are *install  disks*: a file system  whose files are part  of a ROM.
You  cannot write  to them  from V32DOS.  To change  them you  change the
sources  and rebuild.  They  are built  in different  ways,  so they  are
changed in different ways.

| | `C:` (**CART:**) | `B:` (**BIOS:**) |
|--|-----------------|------------------|
| lives in | `V32DOS.v32` | `V32BIOS.v32` |
| made from | tables in `src/fs.c` and `src/cmdtab.c`, modules in `mod/` | a real V32DFS image built from the directory `bios/romvol/` |
| holds | `\README.TXT \HELP.TXT \CONFIG.SYS \AUTOEXEC.BAT \COMMAND.COM \BYTEADDR.SYS \BYTEADDR.TXT \SPACESAVE.SYS \V32DEV.SYS` and `\DOS\*.COM` | the same, plus `\SETUP.COM` and `\EXAMPLES\BAS`, `\EXAMPLES\ASM`; `\DOS` has every command |
| its boot files | `CONFIG.SYS`, `AUTOEXEC.BAT` in `src/fs.c` | `bios/romvol/CONFIG.SYS`, `AUTOEXEC.BAT` (hand-written, never overwritten) |
| to add a file | edit C source (6.1) | drop it into a directory (6.2) |
| room | the cartridge ROM | 10 % of a fixed 393,216-word window must stay free |

### 6.1 `C:` (CART:)

How the pieces fit: when V32DOS  starts it builds `C:`'s directory in RAM
from tables (`dfs_mount_cart` in `src/fs.c`). A  file on `C:` is an entry
of one of four kinds:

| kind | in the source | example |
|------|---------------|---------|
| a **text file** in the root | a C string in `src/fs.c`, a name in `cart_names[]`, a line `cart_data[i] = ...` | `README.TXT`, `CONFIG.SYS` |
| a **stub** in `\DOS` | a row in `stub_file[]`/`stub_cmd[]` in `src/cmdtab.c`; the file's text, e.g. `V32COM BUILTIN DEL`, is generated at boot | `ERASE.COM`, `MKDIR.COM` |
| a **program or driver module** in `\DOS` (or the root) | a module file baked in via `mod/modfiles.h`, listed in `build.sh` and `prog_file[]` | `DIR.COM`, `BASIC.COM`, `BYTEADDR.SYS` |
| a **story file** | `tools/getzork.sh`, `mod/gamefiles.h` | `\GAMES\ZORK1.Z3` |

Because  every  table  has   a  *count*  (`DOS_CART_FILES`,  `DOS_STUBS`,
`DOS_PROGS`) that sizes  arrays and loops, **adding or  removing an entry
means changing the  count too**. The compiler will not  warn you when the
count and the list  disagree; the symptom is a file that  is missing or a
crash at start.

#### Add a text file to the root of `C:`  (tested)

Say you want `C:\NOTES.TXT`. In `src/fs.c`:

1. Raise the count: `#define DOS_CART_FILES 10`.
2. Add the name at the end of `cart_names[]`: `"V32DEV.SYS", "NOTES.TXT"`. (The *position* in the list is the file's index.)
3. Add the contents as a C string near the others, `static char *cart_notes = "Notes on this install disk.\n";`
4. Hand the string to the directory builder in `dfs_mount_cart`: add `cart_data[9] = cart_notes;` next to the other `cart_data[...]` lines (9 is the index from step 2). A *text* file needs nothing else; `cart_packed` is for modules.
5. `make cart`. In the emulator, `DIR C:\` lists it and `TYPE C:\NOTES.TXT` shows it.

A text file added this way is on `C:` only. `B:` gets its text files from
named  strings  in `src/fs.c`,  which  `stageromvol.py`  extracts one  by
one;  to  put  the  file  on  `B:` as  well,  also  use  6.2  (or  extend
`stageromvol.py`).

#### Add a command (a program module) to `C:\DOS`  (tested)

A  command   is  a   C  file  using   the  module   API  (`mod/dosapi.h`;
[docs/MODULES.md](docs/MODULES.md) "Writing one"). The smallest one:

```
    /* mod/zap.c */
    #include "dosmod.h"
    void main(void) { os->puts("ZAP!\n"); }
```

Three edits connect it:

1. **`mod/build.sh`**: add the name to the list of programs: `for m in zap hello keys zm ...` (the name is the file name without `.c`; the output will be `ZAP.COM`).
2. **`src/cmdtab.c`**, three places:
   * `#define DOS_PROGS 33` (it was 32);
   * the name at the end of `prog_file[]`: `"MORE.COM", "ZAP.COM"`;
   * in `stub_make()`: `prog_data[32] = modfile_zap; prog_size[32] = MODFILE_ZAP_SIZE;` (the index is the position in `prog_file[]`; the names `modfile_zap` and `MODFILE_ZAP_SIZE` come from `build.sh`'s naming and the module's name).
3. Build: `make full`. `make` notices `mod/zap.c` and `build.sh` changed, rebuilds the modules and regenerates `modfiles.h`.

Check:  boot  the  cartridge  and type  `ZAP`,  or  `DIR  C:\DOS\Z*.COM`.
**`B:\DOS`  gets  the  command automatically**  (`stageromvol.py`  copies
every `*.COM` from `obj/mod/`), so after `make bios` it is on both disks,
and  SETUP can  copy it  to the  card (SETUP's  list of  big commands  is
separate; a small one is copied with the rest of `\DOS`).

Also: `modnone.h` is  regenerated, so the kernel inside  the BIOS builds.
If your  module needs  a new  service from  V32DOS, that  is a  change to
`struct dos_api` in `mod/dosapi.h` and `src/loader.c` (`MODULES.md`, "API
version"); bump the API version if the table grows.

#### Add an alias (a stub)

A  stub  is a  tiny  file  that  names  a built-in  command:  `ERASE.COM`
contains `V32COM  BUILTIN DEL`. Add one  with a row in  `stub_file[]` and
`stub_cmd[]` and raise `DOS_STUBS`. The command must already exist inside
the kernel (`MKDIR`, `RMDIR`,  `ERASE`, `BYTEADDR`, `SPACESAVE`, `V32DEV`
do). For a  new name you want on  *your own card* only, do  not touch the
sources: `COPY C:\DOS\DIR.COM M:\DOS\LS.COM`.

#### Remove a command from `C:\DOS`  (tested)

Removing is  the reverse,  with one trap:  **`prog_data[]` is  indexed by
number**, so  a hole in the  middle shifts everything after  it. The safe
way is to  move the *last* entry  into the empty slot.  To remove `SORT`,
which is index 30 of 32, with `MORE` at 31:

1. `mod/build.sh`: delete `sort` from the list (leave `mod/sort.c` in the tree if you like; nothing builds it any more).
2. `src/cmdtab.c`: `#define DOS_PROGS 31`; in `prog_file[]` delete `"SORT.COM"` (so `"MORE.COM"` is now index 30); in `stub_make()` write
   `prog_data[30] = modfile_more; prog_size[30] = MODFILE_MORE_SIZE;` and delete the `[31]` lines.
3. **Clean, then build:** `make clean bios-clean && make full`. Without the clean, the stale `obj/mod/SORT.COM` is still there and
   `stageromvol.py` stages it into `B:\DOS` again, so the command disappears from `C:` but survives on `B:`. (Verified: after the clean, `B:\DOS` has no `SORT.COM`, `C:\DOS` has no `SORT.COM`.)

To take out the  last entry (the easy case) just delete  it and lower the
count. To *hide* a command without  changing the sources, put a different
file with its name earlier on the `PATH`; `C:` itself cannot be edited at
run time.

#### Story files

`ZM.COM`  plays  Z-machine  story  files,   but  none  is  included.  `sh
tools/getzork.sh   --cart`  downloads   the  Zork   I  story   file  into
`games/ZORK1.Z3`,  checks it,  and bakes  it into  the cartridge  through
`mod/gamefiles.h` (then  `make games  && make`);  `--bios` stages  it for
`B:` instead (`bios/romvol-extra/GAMES`); `--remove` takes it out of both
again.

NOTE: A cartridge or  BIOS built with a story in it is  for your own use;
do not distribute it. The `.gitignore` already keeps the story out of the
repository. See [docs/COMMAND.md](docs/COMMAND.md).

### 6.2 `B:` (BIOS:)

`B:` is easy to change because it is built from a directory.

#### What is in `bios/romvol/`, and what is not yours

`bios/romvol/` is **partly generated** each time you `make bios`:

| in `bios/romvol/` | where it comes from | edit it? |
|-------------------|---------------------|----------|
| `CONFIG.SYS`, `AUTOEXEC.BAT` | hand-written, **committed** | **yes**: they say how `B:` boots (`DEVICE=B:`, `SETUP /P`, ...) |
| `README.TXT`, `HELP.TXT`, `BYTEADDR.TXT`, `COMMAND.COM` | extracted from `src/fs.c` | no: change `src/fs.c` |
| `SETUP.COM`, `BYTEADDR.SYS`, `SPACESAVE.SYS`, `V32DEV.SYS`, `DOS\*.COM` | copied from `obj/mod/` | no: change the module |
| `DOS\*.COM` stubs | made from `src/cmdtab.c` | no |
| `EXAMPLES\BAS`, `EXAMPLES\ASM` | copied from `examples/*.BAS`, `*.ASM` | no: change `examples/` |
| anything from `romvol-extra/` | copied from `bios/romvol-extra/` | edit the original, see below |

#### Add a file or a directory to `B:`  (tested)

Put it  under `bios/romvol-extra/` with the  path you want it  to have on
`B:`:

```
    mkdir -p bios/romvol-extra/DOCS
    cp mynotes.txt bios/romvol-extra/DOCS/NOTES.TXT
    make bios
```

`bios/romvol-extra/DOCS/NOTES.TXT`       becomes      `B:\DOCS\NOTES.TXT`
(subdirectories are made as needed).

Only `romvol-extra/README.TXT` is not  copied; it explains the directory.
Check it before you start the emulator:

```
    bios/obj/romvol-mem list bios/obj/romvol.memc            # every file of B:, with sizes
    bios/obj/romvol-mem list bios/obj/romvol.memc '\DOCS'
```

(Use  `romvol-mem`, not  `bin/v32mem`: the  ROM volume  is bigger  than a
card, so `mkromvol.sh` builds a special copy of the tool.)

Add only files you may distribute: the BIOS may be passed around.

#### Remove a file from `B:`  (tested)

Deleting it from `romvol-extra/` is **not enough**. `stageromvol.py` only
*copies into* `bios/romvol/`; it never cleans it. A file you removed from
`romvol-extra/` stays in `romvol/` and stays on `B:`. Do both:

```
    rm -r bios/romvol-extra/DOCS
    rm -r bios/romvol/DOCS
    make bios
```

A file that came from somewhere else (a module, an example) is removed at
its source, plus `make clean bios-clean` first, for the same reason as in
6.1 (the stale copy in `obj/mod/` or `bios/romvol/`).

`make bios-clean`  removes `romvol/DOS`,  the three  module files  at the
root of  `romvol/` and  `inc/romvol.inc`, but  not files  you put  in via
`romvol-extra/`.

#### Change how `B:` boots

Edit `bios/romvol/CONFIG.SYS`  and `AUTOEXEC.BAT`  (plain text;  they are
the files V32DOS runs when it  boots from `BIOS:`), then `make bios`. The
shipped ones are

```
    REM V32DOS booted from the V32BIOS ROM disk (B:).         (CONFIG.SYS)
    DEVICE=B:

    ECHO V32DOS booted from the V32BIOS ROM (B:). No prepared memory card.     (AUTOEXEC.BAT)
    SETUP /P
    ECHO Type HELP for the commands.
    DATE
    TIME
```

#### Mind the room

Everything  on `B:`  shares a  393,216-word  window with  the BIOS  code.
`embedkernel.sh` prints how  much of it is used (at  the time of writing,
186,761 of 393,216 words,  47 %) and refuses to continue  above 90 %. The
ROM volume is *byte-addressed*, so a text  file costs a quarter of a word
per character. If the build stops with `the BIOS and its ROM volume use N
of the  393216 words of the  window`, take files out  of `romvol-extra/`,
or  widen  the  window  (`make  bios WINDOW=n`,  a  multiple  of  16,  as
`bios/docs/BOOT.md` describes; the  kernel is linked in  right behind the
window, so the whole BIOS ROM, which  is 1M words, must still hold window
plus kernel. Not tried for this guide).

#### Building only the BIOS

`make plain`  in `bios/` builds the  BIOS with the ROM  volume and kernel
exactly as  they were last made  (no V32DOS rebuild): handy  when you are
only changing a V32BIOS setting or sound.

`make bios-plain` does the same from the project root.

---

## 7. Memory-card images from the host

A memory card is a file  (`.memc`, 262,144 words). `bin/v32mem` reads and
writes  such files  without  starting the  console. It  is  how the  test
sessions prepare their  cards, and a quick  way to put a story  file or a
BASIC program on a card:

```
    bin/v32mem format card.memc                      # blank, word-addressed
    bin/v32mem format card.memc --byteaddr           # byte-addressed: four times the room
    bin/v32mem partition card.memc 64K,*B,32K        # three volumes: word 64K, byte-addressed rest, word 32K
    bin/v32mem insert  card.memc nibbles.bas '\NIBBLES.BAS'
    bin/v32mem list    card.memc
    bin/v32mem extract card.memc '\NOTES.TXT' notes.txt
    bin/v32mem delete  card.memc '\NIBBLES.BAS'
    bin/v32mem parts   card.memc                     # partitions and boot image
    bin/v32mem sys     card.memc boot.bin            # install a boot image (or -r to remove)
```

Text  files  are  stored  with  LF line  ends  (`-b`  keeps  raw  bytes).
Never  touch a  card  file  while an  emulator  has  it inserted.  `CARD`
can  also  be  a  short   name  looked  up  in  `$V32MEM_CARDS`  (default
`/usr/local/Vircon32/Emulator/cards`).

**Scattering files for a  DEFRAG demonstration: `bin/v32frag`.** It moves
the files of a volume apart (a new  order, part of the free space as gaps
between them)  and changes  nothing else:  every path,  size and  byte of
every file, the directory, the boot  sector, the BIOS settings, the other
partitions and  the v32dev  mailbox stay  as they  were. It  takes memory
cards  and v32dev  host  disk  images (raw  words,  any  size), plain  or
partitioned, word- or byte-addressed or compressed. The result is written
to `IMAGE.tmp`, read back and checked file by file before it replaces the
image; the original  is kept as `IMAGE.bak`. Before it  keeps a layout it
runs DEFRAG's  own algorithm on the  directory and only keeps  one DEFRAG
can finish.

```
    bin/v32frag -n -p all card.memc                  # only look: gaps, "scattered %" (as DEFRAG /A), what DEFRAG would do
    bin/v32frag card.memc                            # scatter MEM: (card.memc.bak is the original)
    bin/v32frag -p all --seed 7 --scatter 60 card.memc
    bin/v32frag --disk -p 2 -o frag.img disk.img     # DISK2: of a host disk, into a new file
    bin/v32frag --compare card.memc.bak card.memc    # the same files? (after DEFRAG on the console, too)
```

`--order reverse|keep`, `--gaps N`, `-m`  (a small map before and after),
`-v` (every  file, old and  new place). A  raw 1 MiB  file is taken  as a
card; `--disk`  says it  is a  host disk. On  a compressed  volume DEFRAG
gathers the files too, and clears the free space.

`sh tests/frag.sh` checks it on the host (no emulator).

---

## 8. Tests

```
    sh tests/run.sh                                       # against the stock BIOS
    sh tests/run.sh bin/V32DOS.v32 bin/V32BIOS.v32        # with V32BIOS (compares with tests/golden-v32bios)
    sh tests/run.sh bin/V32DOSOpt.v32                     # the optimized cartridge (make opt), stock BIOS
    sh tests/run.sh bin/V32DOSOpt.v32 bin/V32BIOSOpt.v32  # optimized cartridge and BIOS (make opt bios-opt)
    sh tests/run.sh -u                                    # rewrite the expected screens
    sh tests/run.sh 4 session08                           # only those sessions (also SESSIONS="4 8"; 4, 04, session04 are the same)
```

`run.sh`  makes  a  blank  card,  copies  `tests/files/*`  onto  it,  and
for  each   of  `tests/session01.txt`   ..  `session19.txt`   starts  the
cartridge  in `v32sim  --batch`,  **types the  session**  on a  simulated
`v32kbd`,  dumps the  screen after  every  command and  compares it  with
`tests/golden/sessionNN.txt`. The session waits for the prompt (not for a
number of frames),  so a slower build  still passes. A line  `=TEXT` in a
session fails  the run  unless TEXT  is on the  screen. Sizes,  clock and
memory figures are masked in the dump; nothing else is.

It  prints  `pass  sessionNN`  or   `FAIL  sessionNN`  and  a  diff.  The
other test  scripts (`asmdiff.sh`, `ccdiff.sh`,  `vasdiff.sh`, `frag.sh`,
`fragsim.sh`, `scripted.sh`,  `bios/tests/*.sh`) keep their  status lines
within the same 80 columns; failure  details (diffs, logs) are printed in
full.

**After `make  version`:** nothing to  do. `ver` prints the  version, but
`tests/mask.sed` masks that line (`V32DOS Version VER`), so a new version
no longer changes the expected screens. (Until 20261105 it did, and every
session failed on that one line after each `make version`.)

`run.sh` is a thin wrapper: the work is v32sim's `tools/v32sim-golden.sh`
(the  session syntax  is `tools/v32sim-session.py`;  the card  comes from
`tests/mkcard.sh`;  the masks  are `tests/mask.sed`).  It needs  v32sim's
`tools/`,  which   `tools/simtools.sh`  finds   (the  test   scripts  and
`tools/profile.py`  all ask  it): `$V32SIM_HOME/tools`  (the optional
override), `toolchain/v32sim/tools` (the bundled one, or the checkout it was built from), the  checkout
the  `v32sim`  binary  (or  the  symlink  to  it)  is  in,  an  installed
v32sim's `PREFIX/Vircon32/v32tools/v32sim/tools`  (`make sysinstall`; the
v32tools  tree  v32cc  and  v32cxx  use)  or  `~/.local/lib/v32sim/tools`
(`make     install`),     the    older     `share/v32sim/tools`,     then
`toolchain/src/v32sim/tools`.  `sh  tools/simtools.sh`   prints  the  one
it  finds.  The  stock  BIOS  comes  from  `tools/findbios.sh`  the  same
way:   `$V32DOS_BIOS`,   the   PATH,  `toolchain/bin`,   the   emulator's
`/usr/local/Vircon32/Emulator/Bios/StandardBios.v32`.

`sh  tests/frag.sh`   checks  `v32frag`  (and  `v32mem`   on  the  images
it  scatters)   without  the   emulator.  `sh   tests/nixpart.sh`  checks
`v32mem`'s  v32nix   partitions  (type  4)  without   the  emulator;  `sh
bios/tests/trapvec.sh`  checks  V32BIOS's  fault vector  (headless,  with
`v32peek`;  both exit  0  when everything  passes).  The V32BIOS  goldens
(`tests/golden-v32bios/`) need the  BIOS with the kernel  built in: `make
full && sh tests/run.sh -u bin/V32DOS.v32 bin/V32BIOS.v32` rewrites them.

### The kernel's heap: `MALLOC=tlsf`, `HEAPCHECK=1`, `tests/leak.sh`

```
    make full MALLOC=tlsf          # the kernel's malloc is v32cc's TLSF heap (--malloc=tlsf, v32cc 20261213)
    make full HEAPCHECK=1          # the same, and the heap is checked after every command
    sh tests/run.sh                # with a HEAPCHECK=1 cart: every session also checks the heap
    sh tests/leak.sh               # with a HEAPCHECK=1 cart: does any command leave heap behind?
    sh tests/leak.sh -- "fc tokc1.bas tokc2.bas" "xcopy c:\dos ram:\d /s /y"    # only these
```

The default build keeps the C library's allocator. TLSF works (every session passes with it) but brings V32DOS nothing in
speed: the kernel keeps only a few dozen blocks, so the constant-time search never pays and the sessions run about 1.5% slower
(measured with `tools/profile.py` on sessions 02, 04, 09). What it does bring is checking:

* **`HEAPCHECK=1`** sets an error hook (a `free` of a block already free, or of a pointer that is not the start of a block)
  and walks the whole heap after every command (`V32DOS.c`, `heap_audit`). Either prints `*** heap: ... ***` on the screen,
  so `tests/run.sh` with this cart fails on the session that caused it. All 19 sessions pass clean.
* **`HEAPCHECK=2`** also poisons freed blocks, which finds writes after `free`. Each `free` refills the block it merges with,
  up to the whole free heap (2.7M words), so it is far too slow for the sessions' waits: use it by hand.
* **`tests/leak.sh`** types each command 1 + N times (N=3, `-n N`) and reads the kernel's log of the words in use after every
  command (`heapcheck_log`, `heapcheck_n`, `heapcheck_bad`) with three `--dump` options in one v32sim run (repeatable since
  v32sim 20261213). The first run is a warm-up; after it the figure must not grow. Prints `ok`, `LEAKS N words per run` or
  `HEAP ERROR` per command; exit status 1 if any. A command that waits for a key (`MORE`, `PAUSE`) cannot be checked this way.
  The default list (26 commands, about 15 s) has no leak.

`tests/dev.py`  tests  host  disks  with v32sim's  native v32dev host  (see
[docs/V32DEV.md](docs/V32DEV.md); no v32io needed; `bios/tests/hostdisk.py` boots V32BIOS from one);  `python3 tools/profile.py  basic|asm`
finds where BASIC  and the assembler spend their  instructions (the split
is v32sim's `tools/v32sim-addrprof.py`).

---

## 9. Care and feeding

### What to rebuild after what

| you changed | run |
|-------------|-----|
| `src/*.c`, `V32DOS.c` | `make full` |
| a `mod/*.c`, `mod/dosapi.h` | `make full` (rebuilds modules and `modfiles.h`); changing `dosapi.h` changes the module API, so rebuild *every* module |
| `src/cmdtab.c`, `src/fs.c` (tables) | `make full`; for a *removal*, `make clean bios-clean && make full` |
| `bios/romvol-extra/` | `make bios` |
| `tools/mkhdd.py` (the hard drive sounds) | `python3 tools/mkhdd.py` (writes `assets/hdd.wav` and `src/hdd_cells.h`), then `make full`; the BIOS regenerates its own copy through `bios/tools/mksound.py` |
| `bios/*.c`, `bios/src`, `bios/inc`, BIOS assets | `make bios` (or `make bios-plain` / `make plain` in `bios/`) |
| `examples/*.BAS`, `*.ASM` | `make bios` (they are staged onto `B:`) |
| the compiler or assembler | `make clean bios-clean && make bootstrap BOOT=... && make full && sh tests/run.sh` (`make clean` removes `toolchain/`) |

### Versions

`DOS_VERSION` in `V32DOS.c` is the single source. `make version` shows it
and re-stamps the places that repeat it (`mod/dosapi.h`'s comment); `make
version VERSION=20261123-dev`  (or `V=today`, `V=2026.11.02`) sets  it first
(`YYYYMMDD[-dev]` also sets V32BIOS's `BIOS_DATE`). `BV=1.01`  does the
same for V32BIOS's  `BIOS_VERSION` (`bios/inc/config.h`). Afterwards, run
the tests  and update  the golden  files (section  8). Write  `V32DOS` in
capitals in anything you name after it (`bin/V32DOS.v32`, scripts, docs).

### Cleaning

* `make clean` removes `bin/ obj/ put/ toolchain/`, any `*.zip` **and any `*.patch` file in the project directory,** and `../V32DOS-project-*.zip`. Keep your patches somewhere else,
  or commit them first.
* `make bios-clean` removes the BIOS's `bin/ obj/` and its generated ROM volume files.
* `make clean` removes `toolchain/` too (`make bootstrap` rebuilds it); `make bios-clean` does not touch it.

### Sharing the project

* `make archive` runs `make clean` first, then writes `../V32DOS-project-YYYYMMDD.zip` (the date of the version; without `obj/ bin/ put/` and other zips, so it unpacks into a project directory).
  **It does not leave out `games/*.Z3` or `bios/romvol-extra/GAMES/`.** `.gitignore` skips the last two for git (and does not list
  `toolchain/` at all), but `zip` ignores `.gitignore` (`make clean`, run first, removes `toolchain/`): run
  `make games-clean` before an archive you hand on.
* `make put` builds a flat `put/` bundle (sources, `.md` files, tools) for reloading the project into a context library.

### Troubleshooting

| symptom | usual cause |
|---------|-------------|
| `v32cc: command not found` | you did not source `tools/env.sh` in this shell |
| the cartridge halts at start, or `HELLO` crashes | a build without `--null 0` (the Makefile passes it; custom commands must too) |
| a command is missing from the prompt but its `.c` is there | not listed in `mod/build.sh` and `src/cmdtab.c`, or `DOS_PROGS` not raised |
| a removed command is still on `B:\DOS` | stale `obj/mod/*.COM` or `bios/romvol/DOS/*.COM`: `make clean bios-clean` |
| a file removed from `romvol-extra/` is still on `B:` | also remove it from `bios/romvol/` |
| `embedkernel: ... use N of the 393216 words of the window` | `B:` plus the BIOS are over 90 % of the window (section 6.2) |
| `mkromvol: cannot build obj/romvol-mem` | `bios/obj/` unwritable or stale: `make bios-clean` and retry |
| `png2vircon not built` during bootstrap | `libpng-dev` missing; textures (the BIOS logo) cannot be converted |
| every test session fails on the `ver` line only | the version changed since the golden files were written (section 8) |
| `v32sim not built` | `libreadline-dev` missing; `tests/run.sh` will not run |
| module build says `unexpected start section` | the compiler and assembler disagree about relocation kinds: use matching versions from one bootstrap archive |

---

## 10. Glossary

**Word** The console's unit of memory: 32 bits. One character takes a whole word on a *word-addressed* volume; four share a word on a *byte-addressed* one.
**Cartridge / ROM** A `.v32` file: program, textures, sounds. Read-only.
**BIOS** The program the console runs first. `StandardBios.v32` is the official one; V32BIOS replaces it.
**Memory card** 262,144 words of persistent storage, a `.memc` file in the emulator.
**V32DFS** V32DOS's file system: a signature, a directory of 192 entries, and the data. One *volume*.
**Volume / partition** A V32DFS file system inside a card. A card can hold up to eight, listed in a partition table in the boot sector (`docs/BOOT.md`).
**Module** A program or driver as a file: header, code, relocation tables, checksum. Loaded into RAM by `src/loader.c`.
**Relocation** Fixing up the addresses inside code that was built for one place so that it runs at another.
**Stub** A tiny `.COM` file whose first line (`V32COM BUILTIN DEL`) tells the shell which built-in command to run.
**Install disk** `C:` or `B:`: a read-only volume with the commands and the installer's files.
**Bootstrap** Rebuilding the tool chain from sources, starting from nothing but a compiler for the host.
**ROM definition** The XML `v32as --rom-xml` writes to tell `packrom` which program, textures and sounds make up a cartridge.
**Window** The block of words in the BIOS ROM that holds BIOS code and the ROM volume, in front of the embedded kernel.
**Golden file** The expected screen of a test session, in `tests/golden/`.
