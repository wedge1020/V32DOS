# V32DOS

An     AI     vibe    coded     (using     Claude)     DOS    for     the
[Vircon32](https://www.vircon32.com)  fantasy   console.  It  is   not  a
fully-fledged Operating System, requiring  the `V32DOS.v32` CART in order
to run.

V32DOS is a command  interpreter, a file system and a  small set of tools
that run on the console itself (in the emulator or on real hardware). You
type on a `v32kbd` keyboard, files live  on the memory card, in RAM or in
the cartridge, and the whole system,  down to its own assembler, is built
with the `v32cc` C compiler in this tool chain.

 * **[USAGE.md](USAGE.md)** starting it in  the emulator, first boot, the
   prompt, drives, `CONFIG.SYS`, the programs

 * **[BUILD.md](BUILD.md)** building it, step  by step, and looking after
   it: adding and removing files on the `C:` and `B:` volumes

## AI acknowledgement

Due to the often divisive nature some hold towards AI vibe coded projects
(aka `AI slop`), it should be made known that AI was used in the creation
of this project.

While I do understand the  concepts, have the programming experience, and
could  have accomplished  this myself,  in time,  my recent  explorations
have  found  me becoming  more  of  a  generalist  and indulging  in  the
implementation of ideas, which AI facilitates.

You're welcome not  to use this. I  give you that permission.  I just ask
that you don't complain  about it: what you want and  what I am exploring
are along different paths.

## What is in the box

**V32DOS** is a cartridge (`bin/V32DOS.v32`).  It carries the kernel, the
file  system and  the  shell, and  a read-only  install  disk, `C:`  (the
**CART:** volume), that holds every command as a file.

**V32BIOS** is  an optional companion BIOS  (`bin/V32BIOS.v32`, source in
[bios/](bios/README.md)):  an  Award-style  POST, a  SETUP  utility  with
settings kept on the memory card, a  boot menu, and a `V32DOS` kernel and
install  disk (`B:`,  the  **BIOS:**  volume) linked  into  its own  ROM.
`V32DOS`  does not  need it;  with  it you  do get  access to  additional
functionality, such as the ability to install `V32DOS` onto a memory card
and boot from the card or from a host disk.

What you get at the prompt:

* **Drives.** `MEM:`  the memory  card (up to  eight volumes,  `MEM2:` ..
  `MEM8:`), `RAM:`  and up to seven  more RAM disks, `C:`  the cartridge,
  `B:` the BIOS  ROM disk, `DISK:` .. `DISK8:` host  disks served through
  the v32dev mailbox.

* **A real shell.** `COMMAND.COM` with  `PATH`, batch files (`IF`, `FOR`,
  `CALL`, `SHIFT`,  `%variables%`), redirection  and pipes,  wildcards in
  `DIR COPY DEL MOVE REN`, a command history, Ctrl-C.

* **Commands are files.** Each command is a file in `C:\DOS` that you can
  list, copy, replace or  alias; a file of yours on  the card comes first
  on the `PATH`.

* **Storage that stretches.** Word-addressed  volumes (one character to a
  32-bit word), byte-addressed ones (`BYTEADDR.SYS`, four times the room)
  and compressed  ones (`SPACESAVE.SYS`,  2:1 to 6:1),  side by  side, on
  partitioned cards (`FDISK`).

* **Loadable modules.** Drivers and programs are code read from a file at
  run time ([docs/MODULES.md](docs/MODULES.md)).

* **Programs.**  `EDIT`   (text  editor),  `BASIC`   (a  QBasic-flavoured
  interpreter  with  graphics  and  sound: GORILLA  and  NIBBLES  are  in
  `examples/`), `ASM` (an assembler that writes new `.COM` modules on the
  console), `ZM` (a Z-machine interpreter for Zork and its kin; the story
  files are  not included),  `FIND SORT MORE`,  `CHKDSK` and  `DEFRAG` (a
  full-screen map of  the free space, files moved  crash-safely), and the
  installer `SETUP`. A  hard drive spins up and rattles  when the card is
  used (`HDDSOUND=OFF` to silence it).

## Quick start

You need  a Linux  (or similar)  host with a  C compiler,  `g++`, `make`,
`python3`, `libpng-dev` and `libreadline-dev`, and the tool-chain sources
in one *bootstrap archive*, plus a checkout of **v32sim** (the simulator,
debugger and test tools: `V32SIM_HOME`, default `../v32sim`). The details, and what every step does, are in
[BUILD.md](BUILD.md).

```
    unzip V32DOS-project-YYYYMMDD.zip -d V32DOS
	cd V32DOS
    export V32SIM_HOME=/path/to/v32sim     # or put the checkout beside the project as ../v32sim
    make bootstrap BOOT=bootstrap/V32DOS-bootstrap-YYYYMMDD.tar.gz
    . tools/env.sh               # put it on the PATH
    make full                    # cart + modules + V32BIOS, about 5s
    sh tests/run.sh              # headless regression sessions in v32sim
```

The products  are `bin/V32DOS.v32` (the cartridge)  and `bin/V32BIOS.v32`
(the BIOS). Deploy the BIOS and  load the cartridge in the emulator, with
a memory card inserted and a `v32kbd`  keyboard on a gamepad port (port 3
is the default), and follow [USAGE.md](USAGE.md).

## The documents

| | |
|---|---|
| [USAGE.md](USAGE.md) | start here once it runs |
| [BUILD.md](BUILD.md) | building, installing, the `C:` and `B:` volumes, care and feeding |
| [docs/COMMAND.md](docs/COMMAND.md) | `COMMAND.COM`: `PATH`, batch files, redirection, `SETUP`, RAM disks, the whole command language |
| [docs/V32BASIC.md](docs/V32BASIC.md) | the BASIC interpreter |
| [docs/BOOT.md](docs/BOOT.md) | partitioned cards, the boot sector, boot images (`SYS`), the settings block |
| [docs/BYTEADDR.md](docs/BYTEADDR.md) | `DEVICE=BYTEADDR.SYS`: byte addressing, four times the room |
| [docs/SPACESAVE.md](docs/SPACESAVE.md) | `DEVICE=SPACESAVE.SYS`: compressed volumes (`FORMAT MEM2: /S`) |
| [docs/V32DEV.md](docs/V32DEV.md) | `DEVICE=V32DEV.SYS`: host disks (`DISK:`) |
| [docs/MODULES.md](docs/MODULES.md) | loadable modules, the API table, `tools/v32mod`, writing a command |
| [docs/BOOTSTRAP.md](docs/BOOTSTRAP.md) | the bootstrap archive and how it is cut |
| [docs/V32CC.md](docs/V32CC.md) | how the compiler differs from the stock Vircon32 tools |
| [bios/README.md](bios/README.md), [bios/docs/](bios/docs) | V32BIOS: POST, SETUP, boot devices, the ROM volume, the sound and texture |
| [emulator/README.md](emulator/README.md) | an emulator patch to choose the BIOS from the GUI |

`docs/PROPOSAL-STATUS.md`,    `V32CC-PROPOSAL.md`,   `V32AS-PROPOSAL.md`,
``V32SIM-PROPOSAL.md`,  `V32CXX_FIXES.md`  and  BIOS-C-PORT.md`  are  the
`project's history:  requests made of the  tool chain and what  became of
`them.

## The tool chain

V32DOS is  built with  the tools of  the same family,  none of  the stock
`compile`/`assemble`:

| tool | does |
|------|------|
| `v32cc` | the C compiler (stock Vircon32 C, plus ISO C) and its ISO C library, including the terminal, curses and the on-screen keyboard V32DOS draws on |
| `v32as`, `v32ld` | the assembler and linker |
| `packrom` | puts the program, textures and sounds into a cartridge file (the official tool) |
| `v32mod` | turns a C file into a loadable module (`tools/v32mod.c`) |
| `v32sim` | a debugger and headless simulator (its own project: `V32SIM_HOME`); it types the regression sessions and serves host disks |
| `v32opt` | an optional assembly optimizer (`make opt`, `make bios-opt`) |

`tools/*.c` are small host programs of the project itself: `v32mem` (read
`and  write  memory-card  images  from  the  host),  v32pack`,  `v32rom`,
``v32link`, `v32mod`.

## Layout

    V32DOS.c        the kernel's main file: boot, CONFIG.SYS, the prompt
    src/            the kernel: file system (fs.c), shell, loader, command table, keyboard, graphics, sound
    mod/            the loadable modules: every command that is a program, the drivers, mod/dosapi.h (the API)
    bios/           V32BIOS, with its ROM volume (bios/romvol, bios/romvol-extra)
    tools/          host tools and the scripts that build the tool chain
    examples/       BASIC and assembly programs; C test harnesses
    games/          where tools/getzork.sh puts a story file
    docs/           the documents above
    tests/          the regression sessions and their expected screens
    emulator/       the BIOS-menu emulator patch
    assets/         the beep (tone.wav)
    attic/          retired sources (not part of the archive's build)

## Status

V32DOS  is not  released.  Until it  is, an  incompatible  change to  the
on-card  layout  or  the  module  API is  acceptable  when  it  buys  new
functionality, and a  card may need to be formatted  again. The cartridge
and the BIOS have run on  real hardware. Everything is released under the
license in [LICENSE](LICENSE).
