# Loadable modules — code that arrives as a file

A Vircon32 cartridge is one program, but the CPU runs code from RAM exactly as
it runs it from the cartridge (the BIOS and v32io rely on it). What was missing
was a way to *build* code that can be moved, and a loader. Both exist now:
`tools/v32mod` builds a **module**, `src/loader.c` runs it.

A module is one of three things:

| kind | what `main()` does | afterwards |
|------|--------------------|------------|
| **driver** (`v32mod -d`) | fills in a `struct dos_driver` and calls `os->driver_register()` | stays in memory |
| **program** (`v32mod -p`) | *is* the command; its arguments are in `os->args` | freed |
| **boot image** (`v32mod -b`) | runs with nothing under it (no `os`); never loaded by V32DOS, installed by `SYS` for the BIOS | see [BOOT.md](BOOT.md) |

`C:\BYTEADDR.SYS` is a driver (`mod/byteaddr.c`); `C:\DOS\HELLO.COM` is a
program (`mod/hello.c`). They are ordinary files: `DIR` lists them, `COPY`
copies them, and one on the memory card that comes earlier in `PATH` replaces
the one on the install disk.

## Running one

* A **program** is run by typing its name. The shell finds `NAME.COM` as usual,
  sees that the file begins with the module magic instead of a `V32COM` line,
  and calls the loader.
* A **driver** is loaded by `DEVICE=file` in `CONFIG.SYS`, or by its own command
  (a stub such as `C:\DOS\BYTEADDR.COM`, `V32COM DRIVER BYTEADDR.SYS`).
  `DEVICE=` with a bare name looks in the root of the boot device, then `C:\`,
  then `C:\DOS`; with a path it looks only there.

The loader checks the header, the sizes and a checksum, refuses a driver run as
a program and vice versa, and refuses a module built for a newer API than
V32DOS has. Messages: `... is not a module file`, `bad module header`,
`damaged module file`, `needs a newer V32DOS`, `Not enough memory to load ...`,
`Bad or missing driver: NAME`.

## Writing one

A module is a C file for v32c, with **no libc**. (The libc has state of its own,
the terminal and the allocator among it; a second copy inside the module would
not share it with V32DOS. `v32mod` builds the module as a program of its own,
so a stray `printf` simply will not link.) The first line is

```c
#include "dosmod.h"
```

which declares the module's one important global, `os`, and a set of macros that
let code written for V32DOS itself (`dfs_wread`, `dfs_dir`, `upch`, `streq`...)
compile unchanged against the API table. Then:

```c
void main(void)
{
    os->puts("Hello\n");
}
```

One trap: the names `dfs_wread`, `dfs_devname`, `dfs_unit`, `upch`, `streq`, `slen`, `scopy`, `sappend`, `dfs_state`, `dfs_locked`, `dfs_dir`, `dos_dev_by_name`, `dfs_driver_changed`, `dos_driver_register` and `dos_driver_load` are macros that already expand to `os->...`. Write `dfs_devname(d)`; writing `os->dfs_devname(d)` expands twice and fails to compile ("os is not a member"). Every other member is written `os->name`.

Rules:

* `os` is the first global, i.e. word 0 of the module's data. The loader sets it
  **after** the module's globals are initialized and **before** `main`. Do not
  use `os` in a global initializer.
* Globals and string literals work (they are initialized by code, which runs
  from the loaded image). So do function pointers, structs and arrays.
* A driver's functions are called by V32DOS later, through the pointers it
  registered, on the caller's stack.
* A module is trusted code in V32DOS's address space, not a sandbox.

### The API table (`mod/dosapi.h`, `struct dos_api`)

| member | what |
|--------|------|
| `version`, `args` | the API version; a program's command tail |
| `puts`, `putc`, `putd` | write a string, a character, a decimal number to the screen |
| `malloc`, `free` | memory (sizes are in words) |
| `upch`, `streq`, `slen`, `scopy`, `sappend` | the string helpers |
| `dfs_wread`, `dfs_wwrite` | raw words of a device |
| `dfs_devname`, `dfs_unit`, `dfs_driver_changed`, `dos_dev_by_name` | device names and units |
| `state`, `locked`, `dirs[d]` | `dfs_state[]`, `dfs_locked[]`, `dfs_dir[d]` for every device (the `dfs_dir` macro means `os->dirs`; a device that is not there, `DOS_ST_ABSENT`, has an empty directory) |
| `driver_register`, `driver_load` | the driver table |
| `fopen`, `fgetc`, `fputc`, `fclose`, `print_error` | files, as `dos_fopen` etc. |
| `flush` | make the screen current |
| *version 7 (the driver struct):* `layer_open`, `layer_close`, `layer_make`, `layer_read`, `layer_write`, `layer_free` in `struct dos_driver` | a **layer driver** owns a volume's logical space instead of a file format: the volume holds a V32DFS volume that the storage layer reads and writes through these (`mod/spacesave.c`, see [SPACESAVE.md](SPACESAVE.md)). A module built for API 6 or earlier is refused ("rebuild it"). |
| *version 6:* `ramdisk_create(device, words)`, `ramdisk_remove(device)`, `ramdisk_words(device)`, `is_ram(device)` | the dynamic device table: sixteen slots, 0-6 fixed, 7-13 are RAM1: ... RAM7:, made and removed at run time (`mod/ramdisk.c` is the example). `device` < 0 in `ramdisk_create` takes the first free name. **API 6 changed the table:** the old `dir[]` member is gone, so `DOSAPI_MIN_VERSION` is 6 and a module built before is refused ("rebuild it") |
| *version 5:* `getkey`, `keyhit`, `getline`, `frame`, `ticks`, `term_goto`, `term_attr`, `term_set`, `term_get`, `term_text`, `term_fill`, `exists` | the keyboard, the 80x24 screen and the frame clock, for programs that talk to the user (see below; `mod/keys.c` is the example) |
| *version 4:* `dirs`, `card_present`, `card_read`, `card_write`, `part_base`, `part_span`, `remount` | the seven devices (MEM: MEM2: MEM3: MEM4: RAM: CART: BIOS:), the raw card, a volume's place on it (SYS; see [BOOT.md](BOOT.md)) |
| *version 3:* `parse_path`, `find`, `volume`, `path_last`, `path_list_child`, `wild_match`, `split_wild`, `ljust`, `rjust`, `writable`, `write_dir`, `delete` | paths, wildcards and directories (DIR, COPY, DEL) |
| *version 2:* `dos_version`, `cls`, `get_time`, `mkdir`, `rmdir`, `rename`, `drive`, `drive_usable`, `free_units`, `total_units`, `data_start`, `comma_num` | what the simple commands need |

The table only ever grows at its end, and `version` says how much of it there
is, so a module built for version N runs on any later V32DOS. There is no
variadic `printf` in it: v32c cannot declare a pointer to a variadic function,
and `puts`/`putd` cover the need.

### Talking to the user (version 5)

A program that is more than a filter needs to read keys and place text.
`getkey()` waits for a key and returns a character or one of the `DOS_KEY_*`
codes (arrows 1-4, F1-F12 14-25, ESC 27...); `keyhit()` returns the same or -1
at once, so a game can poll; `getline(buf, max)` reads and echoes a line (backspace edits,
ESC clears) and returns its length. `frame()` shows the screen and waits for the
next frame; `ticks()` counts frames (60 a second), which is also the clock for
a random seed. The screen is `DOS_ROWS` x `DOS_COLS` (24 x 80) cells, a cell being a
character or'd with `DOS_ATTR_REVERSE` and/or `DOS_INK(n)`: `term_set`/`term_get` one
cell, `term_text` a string, `term_fill` a block (all clipped to the screen),
and `term_goto`/`term_attr` position and style what `puts`/`putc` write
next (so an interpreter can print a status line in reverse video above
scrolling text). `exists(path)` asks, quietly, whether a file is there.

`KEYS.COM` (`mod/keys.c`) exercises every one of them: it shows the code of each key,
and F1 reads a line.

## ZM.COM: a runtime written as a module

`ZM.COM` (`mod/zm.c`, about 1,000 lines) is a **Z-machine version 3 interpreter**: it plays Infocom-format
story files (`.Z3`: Zork, Planetfall, Hitchhiker's, anything ZILF or Inform builds for version 3).

```
ZM M:\ZORK1.Z3
```

It is the worked example of a module that has a *runtime of its own*: it loads a data file through the file API
(one byte per word, so a 90 KB story costs 90 K words of the console's 4 M), owns the keyboard and the screen
through the version 5 calls, saves and restores games as files, and frees everything when it ends.
Row 0 is a status line in reverse video (room, score and moves, or the time); rows 1-23 are the story's text,
word-wrapped at 79 columns with a `[MORE]` pause after 21 lines. `SAVE` and `RESTORE` ask for a file name
(default: the story's name with `.SAV`, in the current directory, so `MEM:` or a drive prefix if that is
read-only): a save is a few hundred bytes, the changed bytes of dynamic memory and the call stack.
`RESTART`, `VERIFY`, `QUIT` and the other version 3 opcodes are all there; sound, windows and timed
input are not (they are not version 3).

The module is not specific to Zork. The story file is *data*: the Zork I source was released under the MIT
licence in 2025 (github.com/historicalsource/zork1, which also carries `COMPILED/zork1.z3`), so it can be put on the memory card with
`v32mem insert card.memc zork1.z3 M:\ZORK1.Z3`. It was tested against Zork I (release 119) on the
real console emulator: rooms, objects, the lamp, combat, SAVE / RESTORE / RESTART.

## ASM.COM: modules made on the console

`ASM.COM` (`mod/asm.c`, about 2,100 lines) is the Vircon32 assembler of the host tool v32as, as a module: the same
language, the same encoding, **byte for byte the same VBIN** as the official `assemble` (checked on the whole 196 K-word
V32DOS source, on the v32as test suite, and on 3,000 random float literals). A hand-written scanner replaces flex/bison.
It also reads what the C compiler writes: `%define NAME value`, `.local` labels, `label+N`, `%ifdef`, `datasym` ([ASM-NOTES.md](ASM-NOTES.md); its output equals the host `v32mod`'s for every module of the tree).

```
ASM [options] file.asm [more.asm ...]
  -p       a PROGRAM module, a .COM that V32DOS runs (the default)
  -d       a DRIVER module (.SYS)
  -c       a cartridge VBIN (code at 0x20000000)      -b   a BIOS VBIN (0x10000000)
  -o FILE  the output (default: the first source's name + .COM / .SYS / .VBN, in the current directory)
  -a N     the API version the module asks for (default: this V32DOS's)
  -l       list the labels
```

**No further tool is needed to make a `.COM` or `.SYS`.** The assembler knows every label, so it knows which words of the
image are addresses, and writes the module's relocation lists itself: the loader can run the result anywhere. (There is no
`.EXE`: the module *is* the executable format; `V32M` is its magic.) `CC.COM` compiles C on the console (below); `v32mod` remains the host tool.

The convention is the loader's (see *Writing one*): `_main:` is the entry point and ends with `ret`. The assembler
predefines the label `_os` (the word that holds the API table pointer, `mov R1, [_os]`), `os_<member>` (the word offset of
each `struct dos_api` member, from `mod/asmapi.h`, generated by `tools/mkasmapi.sh` from `dosapi.h`), and the constants
(`DOS_ROWS`, `DOS_KEY_ESC`...). To call the system: reserve the arguments with `isub SP, n`, put them at `[SP]`, `[SP+1]`..., load
the function pointer (`mov R1,[_os]` `iadd R1,os_puts` `mov R1,[R1]`), `call R1`; the result is in R0. A call does not
preserve any register but SP and BP, so a value that must survive one lives in memory. `examples/HELLO.ASM` is a complete program:

```
M:\>ASM HELLO.ASM
95 words, 7 code and 4 data relocations -> HELLO.COM
M:\>HELLO
Hello from assembly! Counting down: 5 4 3 2 1
```

Errors are `FILE(LINE): error: text`; nothing is written if there is one, and the errorlevel is 1 (0 on success). Differences from the host tool: no listing,
debug file, stepper or REPL; a float literal that rounds below the smallest normal float becomes zero.
`examples/asmhost.c` runs the same `mod/asm.c` on a PC (`cc -w -I mod -o asmhost examples/asmhost.c`).
The module is 24 K words and needs about 1.2 M words of heap for a module, 2 M for a cartridge.

## Building a module on the console: CC

`CC FILE.C` (`mod/cc.c`) compiles a module-style C file with v32cc, runs `ASM -p` on the result through `os->exec` (API 19) and writes
`FILE.COM` (`.SYS` with `-d`) next to the first source. The source includes `dosmod.h` and uses the API table; there is no C library. Its options,
the include path (`C:\INC` holds `DOSMOD.H` and `DOSAPI.H`), what it cannot do and its costs are in [CC.md](CC.md) and under *CC* in
[COMMAND.md](COMMAND.md).

## Building

```
make mods          # every module, then mod/modfiles.h for the cartridge
v32mod -d -o BYTEADDR.SYS mod/byteaddr.c
v32mod -p -o HELLO.COM    mod/hello.c
```

`v32mod` (`tools/v32mod.c`, a host program) runs `v32cc` and `v32as`, so those must be in `PATH`
(it used to run `v32c`, `compile` and `assemble`; the old version is `attic/v32mod-v32c.c`). The module is compiled once with `v32cc --pic-data`
(globals as `__data_base+N`); `v32as -r` lists every address word as `C` (code) or `D` (data), which become the module's two
relocation lists. (Before 2026-10-25 the data ones came from building twice with `--data-base 0` and `16` and comparing.) Options: `-d`/`-p`/`-b` kind, `-I dir`
include path (the source's own directory is always searched), `-w dir` for the
intermediate files (kept for inspection), `-O` to run `v32opt -O3` on each
variant (about 3 % smaller with the stock compiler's output; not tried with v32cc's), `-c name file.h` to also write the module as a C
array, which is how a module is baked into the cartridge as one of its files.
`mod/build.sh` does exactly this for every module and writes `mod/modfiles.h`,
which is kept in the tree so that building the cartridge alone still works;
rerun it when a module or `mod/dosapi.h` changes.

On the install disk a module is a binary file (`DIR` shows its size in bytes or
words like any file). Every byte is a plain 0–255 character, so a module
survives any volume, byte- or word-addressed.

**How a module is baked into the cartridge.** `-c` writes each module as a
string literal of printable characters, five to every 32-bit word (base 85, like
Ascii85; the alphabet is the characters 35–121 without `?` and `\`). A plain
string literal is the one thing the Vircon32 compiler keeps as ROM *data*: a
`char name[] = {...}` initializer becomes code (six words or so per element, run
at every start and held in RAM), and a literal with a control character in it is
turned into one as well. Packed, the thirteen modules cost about 37,500 words of
ROM and no RAM; as arrays they cost about 180,000. `DIR` lists the module at its
real size; opening it (`cart_decode` in `src/fs.c`) unpacks it into a block of
memory that is freed at close, so a program is unpacked, run and dropped.

## How it works

**Vircon32 code addresses are absolute** (`0x20000000 + word`; globals are RAM
addresses from 0), so code can only be moved if it knows which of its words are
addresses. The compiler does not say. But the instruction set has fixed-length
instructions with a full extra word for every immediate, so `v32mod` asks the
toolchain three times and compares, word by word:

* **A** — the module as it is;
* **B** — the same, with 7 padding words in front of the assembly: every code
  address is larger by 7;
* **C** — the same, with a 16-word array of globals in front of the source:
  every global address is larger by 16.

A word is a *code relocation* if B has it larger by exactly 7 (and it is a code
address), a *data relocation* if C has it larger by exactly 16; every other word
must be identical in all three or the tool stops. Nothing is guessed, and no
instruction is decoded. A sentinel global, appended last, gives the size of the
module's data.

**The module file** is 32-bit words, each stored as 4 bytes, low first (a boot
image has kind 3 and API version 0):

| word | |
|------|-|
| 0 | magic `V32M` |
| 1 | file format (1) |
| 2 | kind: 1 driver, 2 program, 3 boot image |
| 3 | API version it was built for |
| 4 | image words · 5 data words · 6 code relocations · 7 data relocations |
| 8 | checksum of everything after the header |
| 9… | the image, then the code relocation indices, then the data relocation indices |

**Loading**: `malloc` the image and the data; read the image; add
`(address of image) − 0x20000000` to each listed code word and the address of
the data block to each listed data word; then call the global initializer
(image word 1 is its address, from the start section `call init / call main /
hlt` the compiler writes), set `os` (data word 0), and call `main` (image
word 3).

## Commands as programs

Fifteen commands of `C:\DOS` are now program files, not stubs: `ECHO VER CLS DATE TIME
TYPE MD RD REN FREE DIR COPY DEL MOVE SYS` (`mod/echo.c` ... `mod/sys.c`), beside `HELLO.COM`, `KEYS.COM` and `ZM.COM`
(and `BOOTDEMO.SYS`, a boot image). Each
was ported by replacing `printf`/`dos_*` calls with the API table; the built-in
code stays in the cartridge as well, as the fallback when there is no
`COMMAND.COM`, and for the aliases that still say `V32COM BUILTIN` (`MKDIR`,
`RMDIR`, `ERASE`). A command file earlier in `PATH` wins over either, so a
replacement `TYPE.COM` on the memory card is picked up without any change.
Sizes on the install disk run from 132 words (`CLS`) to 8,228 (`SYS`).
`SYS` exists only as a program: it is the first command with no built-in twin.
`COPY` (both forms) now accepts a directory, or a device by itself, as the
destination (`COPY C:\README.TXT MEM:`): the file keeps its name.

`HELP KBD FORMAT FDISK EDIT BASIC` are program files too (`mod/help.c`, `kbd.c`, `format.c`, `fdisk.c`,
`edit.c`, `basic.c` with `basgfx.h`, `gfx.h`, `snd.h`): API version 10 gave them what they needed (below). The only
commands left in the cartridge are the internal `CD PATH EXIT`, and the built-ins `MKDIR RMDIR ERASE BYTEADDR
SPACESAVE` that the stubs name (and `?`, which runs HELP). BASIC is the largest program (about 40,000 words; SETUP
treats it as a big command, like ZM and ASM). A module has no libc: `mod/modio.h` is its `printf`/`sprintf`, and
`mod/basic.c` starts with a small prelude of macros that map the interpreter's `malloc`, `v32term_putc`... onto the table.
**`os` must be the module's first global**: it has to be data word 0 (`v32mod` refuses a module where it is not; v32cc, built with `--data-base 0`, puts it there).

## Things that are still missing

* **No unload.** A driver stays until reset; a program is freed when it returns.
* **No overlap protection.** A module shares the stack and the address space.
* A byte-addressed card cannot hold the driver that unlocks it (see
  [BYTEADDR.md](BYTEADDR.md)); the install disk can.
* A program's module image is decoded into RAM when it is run: BASIC takes about 1.7 s to load.

## In the source

| file | what |
|------|------|
| `mod/dosapi.h` | the constants, `struct dfs_entry`, `struct dos_driver` and `struct dos_api` shared by V32DOS and modules |
| `mod/dosmod.h` | the module side: `os` and the macros |
| `mod/byteaddr.c`, `mod/bya_read.h` | the BYTEADDR.SYS driver |
| `mod/hello.c` | the example program |
| `mod/asm.c`, `mod/asmapi.h`, `tools/mkasmapi.sh`, `examples/HELLO.ASM`, `examples/asmhost.c` | the assembler, its generated API table, the generator, an example, the PC harness |
| `mod/sys.c`, `mod/bootdemo.c` | the SYS program; a boot image that checks its own relocation ([BOOT.md](BOOT.md)) |
| `mod/build.sh`, `mod/modfiles.h` | build every module; the generated header the cartridge includes |
| `mod/help.c` ... `mod/basic.c`, `mod/modio.h` | the six commands that were built in, and the module `printf` |
| `mod/partok.h` | which partition-table entries are volumes (shared by the kernel and FDISK) |
| `mod/modnone.h` | the same names as `modfiles.h` with nothing in them: the kernel built into V32BIOS (`-DV32DOS_ROMHOST`) |
| `tools/v32mod.c` | the host tool |
| `src/loader.c` | the loader and the API table |
| `src/bootrd.c` | the placeholder for BYTEADDR.SYS |
| `src/driver.c`, `src/shell.c`, `src/config.c`, `src/cmdtab.c`, `src/fs.c` | placeholders and `present`; `V32COM DRIVER`, program files; `DEVICE=` loading files; the stub and program tables; the install disk's new files |

## API version 8

Added at the end of `struct dos_api` (append-only):

- `heap_info(start, end, used, free, largest)` -- the heap, for MEM.
- `partition(count, size[], mode[])` -- lay the card out and format every
  volume (1 on success). `mode[i]` 1 = byte-addressed (BYTEADDR.SYS on).
- `format(device, mode, space)` -- FORMAT a volume: mode 1/0/-1, space
  2-6 / 0 / -1. 1 when READY afterwards, else 0 (see `print_error`).
- `device_line(value)` -- the value of a CONFIG.SYS `DEVICE=` line.
- `boot_device()`, `in_bios()` -- where this session booted from, and
  whether the kernel runs from the BIOS ROM.

## API version 9

Added at the end of `struct dos_api` (append-only; a module built for 7 or 8 still runs):

- `set_errorlevel(n)` -- the exit status a batch file's `IF ERRORLEVEL` sees after the program (0 = success). V32DOS
  clears it before every command and sets it to 1 when a command prints an error.
- `term_color(ink)` -- the colour (a Vircon32 `0xAABBGGRR` word) of ink 0-15; `DOS_INK(3)` is yellow, `DOS_INK(4)` blue.
- `term_paper(color)` -- set the screen's background and return the old one (-1 only asks). The screen is repainted in
  the new paper; `os->cls()` fills it. **V32DOS puts the old paper back when the program returns**, so a program that
  forgets (or is cancelled) cannot leave the console blue. `DOS_RGB(r, g, b)` (0-255 each) makes a colour.

SETUP uses all three: `os->term_paper(DOS_RGB(0, 0, 170))`, `os->term_attr(DOS_INK(3))`, `os->cls()`; the title bar is
`DOS_ATTR_REVERSE` text (blue on yellow).

## API version 10

Added at the end of `struct dos_api` (append-only), so that HELP, KBD, FORMAT, FDISK, EDIT and BASIC could leave the
cartridge (the comments in `mod/dosapi.h` have the details):

- `driver_serving(device, what)` -- is BYTEADDR.SYS / SPACESAVE.SYS on for a device? `last_error()` -- the `DOS_ERR_*`
  code of the last failure (the codes moved into `dosapi.h`). `fsize(h)` -- the size of an open file.
- `show_devices()` -- the device list of FDISK and the boot banner.
- `kbd_port(port)`, `kbd_connected()`, `kbd_poll()` -- the v32kbd keyboard (KBD; BASIC polls between lines).
- `set_pump(fn)` -- a function called whenever the keyboard is polled while a program waits (BASIC keeps its music going
  with it). A program removes it (`set_pump(0)`) before it ends; the loader clears it too.
- `term_ink`, `term_paper_set`, `term_redraw`, `term_text_blank`, `term_text_repaint` -- what BASIC's `SCREEN 9` needs
  to draw pixels beneath the text.
- `tone_sound(&loop_start, &loop_end)` -- the square-wave sound PLAY, SOUND and BEEP pitch: the cartridge's, or the BIOS's.

`dos_hook` is the type of such a callback: `void (*)(void)`. A program passes `0` to take the hook away.

## API version 11

Host disks (see `V32DEV.md`). Added at the end of `struct dos_api`:

- `disk_register(struct dos_disk *d)` -- make `DISK:` ... `DISK4:` (device 14..17). A `dos_disk` has `name`, `words`,
  `readonly`, an `id` of the driver's choosing and `read(id, dst, off, n)` / `write(id, src, off, n)` callbacks (return
  0 for success; a failure becomes `DOS_ERR_IO`, 18). It returns the device number or a negative error, mounts the
  volume and allocates its directory; **a failed mount leaves the device absent**.
- `disk_remove(device)`, `disk_device(d)` (which device a disk is), `disk_remount(device)` (re-read after the host image changed).

`DOS_DEVICES` is now 18. `mod/v32dev.c` is the example driver (it stays resident: `driver_register`, `DEVICE=V32DEV.SYS`
or the `V32DEV` command). Disks are word-addressed; BYTEADDR.SYS and SPACESAVE.SYS do not serve them.

## API version 13

Speed of compressed and byte-addressed volumes. `struct dos_driver` gained, at the end, `layer_sync(device)` (a layer
that keeps written data in memory stores it; 0 if the card had no room; called when a file is closed, and the driver's
`poll` runs before each prompt) and `write_entry(device, i)` (commit directory entry i only). The file system keeps a
sum of every directory entry as it is on the device and writes back just the entries that changed (one write from the
first to the last of them), where it used to write the whole directory each time: 192 entries, which a compressed or
byte-addressed volume had to repack or recompress. A driver without `write_entry` still gets `write_dir`.
A file that cannot be written because the disk did not answer now says so (`The disk did not answer`) instead of
`Disk full`.

## API version 12

Redirection and pipes, and eight card volumes. Added at the end of `struct dos_api`:

- `stdin_redirected()` -- 1 while the input is a file or a pipe (`cmd < file`, `a | cmd`). Then `getline` does not echo and
  returns **-1 at the end of the input** (a last line with no line end is still returned first). `getkey`/`keyhit` are not
  meant for such input.
- `output_is_screen()` -- 0 when `puts`/`putc`/`putd` go to a file, a pipe or NUL. Output needs nothing else from a
  program: it follows the redirection of the line it was started from.
- `getkey_tty()` -- waits for a key of the keyboard itself, whatever the input is (`MORE` asks with it).

`struct dos_driver` gained `poll` (called before each prompt for a loaded driver; keep it quick and quiet: V32DEV.SYS
looks for a swapped host image with it). `DOS_DEVICES` is 22: the card's volumes are `MEM:`, `MEM2:` .. `MEM4:` (4-6)
and now `MEM5:` .. `MEM8:` (18-21); `DOS_VOLUMES` is 8, and `DOS_VOL_DEV(i)` / `DOS_DEV_IS_CARD(d)` turn a volume number
into a device and ask whether a device is one. `mod/find.c`, `sort.c` and `more.c` are filter examples.

## API version 14

`breakhit()` (added at the end of `struct dos_api`) -- 1 once after the person pressed **Ctrl-C**, else 0; it reads the
keyboard device first. A program that works for a long time calls it now and then and stops when it says 1 (BASIC does
it between lines, `TYPE` at each line end). Ctrl-C is not a key: it is never typed, never queued, and `getkey` / `getline`
see it as the key 3 (a line reader takes it like ESC); it is cleared when a program starts. Output (`puts`, `putc`, ...)
now reads the keyboard device too, once a frame, so that keys, their releases and Ctrl-C are not lost while a command
prints for a long time; type-ahead waits in the key queue.

## API version 15

Host disk partitions and compression on disks. **`DOSAPI_MIN_VERSION` is 15**: every module must be rebuilt
(`rm -f mod/modfiles.h; make mods`) and copies of old modules on a card replaced (`SETUP /R`). `DOS_DISKS` is 8 and
`DOS_DEVICES` 26: `DISK:`..`DISK4:` are 14..17 and `DISK5:`..`DISK8:` 22..25 (`DOS_DISK_DEV(i)`, `DOS_DEV_IS_DISK(d)`).
Added at the end of `struct dos_api`:

- `media_read(device, dst, off, n)`, `media_write(device, src, off, n)` -- a volume's own storage (a card volume or a
  host disk volume) below any compression layer; 1 or 0 (`dos_errno`). SPACESAVE.SYS reads and writes its container
  with them. `off` and `n` are within the volume's span.
- `disk_volumes(device, devs)` -- the devices that share the host disk of `device` (a partitioned disk has several),
  in order of position; returns how many (`devs` holds `DOS_DISKS`).
- `disk_layout(device, bs, bootsz, total)` -- 0 plain, 1 partitioned (the boot sector's first `BOOT_HEADER` words in
  `bs`), -1 damaged, -2 I/O error; `total` is the disk's size in words.
- `disk_partition(device, count, size, mode)` -- lay the disk out again: `count` 0 is one plain volume, 1..8 partitions of
  `size[i]` words (0: an equal share), `mode[i]` 1 byte-addressed (the driver must be on), and format them. Refuses a disk
  with a volume in use. 1, or 0 with `dos_errno`.
- `disk_remount(device)` now returns the first volume's device (or -1), and re-reads the table: if the image's layout
  changed, the volumes are made again.

## API version 16

The whole host disk, for `SYS` (`DOSAPI_MIN_VERSION` stays 15). Added at the end of `struct dos_api`:

- `disk_read(device, dst, off, n)`, `disk_write(device, src, off, n)` -- words of the host disk `device` is a volume of,
  counted from the disk's first word (the card header, the boot sector and the boot image areas are there). The
  volumes are not told: keep out of them. 1, or 0 with `dos_errno` (not a host disk, out of range, read-only, the host
  did not answer).
- `disk_partition`: `mode[i]` 2 makes entry i a boot image area (`PART_BOOT`, `size[i]` words, at least
  `PART_BOOT_MIN`; one at most, and one volume at least) instead of a volume. `partition` (the card) does the same.
  `mode[i]` 3 makes it a v32nix volume (`PART_NIX`, a size like a volume's, not formatted, no drive letter, its first 1024 words
  cleared so that no stale v32nix super block survives; a layout needs a volume or a v32nix volume): API version 18.

## API version 17

CHKDSK and DEFRAG (`DOSAPI_MIN_VERSION` stays 15). Added at the end of `struct dos_api`:

- `unit_read(device, dst, off, n)`, `unit_write(device, src, off, n)` -- the units of the volume `device` itself (words, or
  bytes on a byte-addressed volume), counted from the volume's first unit, **below** any compression layer's rules but inside
  the volume (the header and the directory are units too). A file's `start` and `size` are in these units. 1, or 0 with
  `dos_errno` (not a card, host disk or RAM disk, out of the volume, read-only, the host did not answer). Write a file's
  directory entry only after its data is in place: that is the whole of crash safety (DEFRAG).
- `volume_sync(device)` -- have everything written so far reach the device (`dfs_sync`).
- `hdd_sound(on)` -- the hard drive sounds (src/hdd.c): 0 off, 1 on, -1 only asks; returns the old setting.

`mod/dfsscan.h` is the directory read as a map of the space (the files in order of start, the gaps between them), shared by
`chkdsk.c` and `defrag.c`.

## API version 18

The v32nix partition type (`DOSAPI_MIN_VERSION` stays 15). No new member of `struct dos_api`:

- `PART_NIX` (4), a partition-table type for a v32nix volume, and `mode[i]` 3 in `partition` / `disk_partition`: entry i is a v32nix volume of
  `size[i]` words, not a V32DFS one. It is not formatted and gets no drive letter, so `MEM:`, `MEM2:` ... number the type-1 entries only; its first
  1024 words are cleared. A layout needs a V32DFS volume or a v32nix volume. A module that uses it needs 18, or an older V32DOS would lay the
  entry out as a plain volume (the loader refuses such a module).

## API version 19

CC.COM (`DOSAPI_MIN_VERSION` stays 15). Added at the end of `struct dos_api`:

- `exec(line)` -- run `line` as if it had been typed at the prompt (path search, redirection, batch files and all; at most `DOS_LINE_MAX`
  characters). Returns the errorlevel the command left (0 success, 1 it printed an error or failed). The caller's own arguments (`os->args`) and
  errorlevel are unchanged afterwards. The command may be a program module, which is loaded next to the caller. CC uses it to run ASM. The caller's Ctrl-C flag and pump
  hook are put back too. A line of `DOS_LINE_MAX` characters or more is not run (1). A program whose own output is piped must not `exec` a line with a
  pipe of its own (the two would share the shell's temporary file).
- `MOD_MAX_WORDS` = 524,288: the loader's limit on a module's image and on its data (it was 65,536 up to API 18). A module larger than 65,536 words
  is a module built for 19: an older V32DOS refuses it as `bad module header` or `needs a newer V32DOS`.
- `tools/v32mod.c` has `-A file.asm` (pack an assembly already written by `v32cc --pic-data`, the data size from the `.sym` file).
  `mod/buildcc.sh` builds `obj/mod/CC.COM`; `mod/ccnone.h` is the empty `mod/ccfiles.h` for the kernel inside V32BIOS.

## API version 20

Games (`DOSAPI_MIN_VERSION` stays 15; `src/game.c`; tutorial chapter 23). Added at the end of `struct dos_api`:

- `gfx_begin()` / `gfx_end()` -- the program gets the whole screen (the text cells are saved and blanked); `gfx_end` restores them and the
  cursor. A program that ends without `gfx_end` gets it from the loader, and its tones are stopped.
- `gfx_clear(color)`, `gfx_rect(x, y, w, h, color)`, `gfx_text(x, y, s, color, scale)` -- drawn on the GPU at once (640 x 360; the BIOS
  font, 10 x 20 x scale). A colour is 0..15 (the text palette) or `DOS_RGB(r, g, b)`. A draw past the frame's pixel budget is dropped.
- `pad(port)` -- held buttons as bits `DOS_PAD_*` (-1: nothing connected); `pad_frames(port, button)` -- frames held, 1 on the press. The
  v32kbd keyboard's port reads as the keyboard mapped to buttons; keys down when a program starts count as up until pressed again.
- `sound(channel, hz, frames)` -- a square-wave tone on channel 0..3 (SPU 1..4); `frames` 0: until stopped; `hz` 0 stops.
- `rnd(n)` -- 0..n-1 from the console's generator.
