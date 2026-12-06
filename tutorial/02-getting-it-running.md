# 2. Getting it running

**Readers:** everyone. Newcomers: follow the numbered steps and skip the notes marked for other readers. Programmers and maintainers: the build is explained in full in [BUILD.md](../BUILD.md); here it is the short path.

By the end of this chapter you have a `V32DOS.v32` cartridge, an emulator (or a simulator) that starts it with a keyboard, and a prompt on the screen. There are two roads: **play** (build the cartridge, load it into the Vircon32 emulator) and **script** (run it headless in v32sim, which is how this series produced its screens and how V32DOS tests itself). Most readers want the first; the second is short and worth knowing.

## Contents

- [What you need](#what-you-need)
- [Step 1: build the cartridge](#step-1-build-the-cartridge)
- [Step 2: the emulator](#step-2-the-emulator)
- [The keyboard](#the-keyboard)
- [Step 3: start it](#step-3-start-it)
- [Running headless in v32sim](#running-headless-in-v32sim)
- [A checklist](#a-checklist)
- [Troubleshooting](#troubleshooting)
- [Try it](#try-it)

## What you need

| | |
|---|---|
| a Linux, macOS or similar host | to build the cartridge. The project builds mainly on macOS and Linux; Windows is untested. With `make`, a C compiler, `g++` (C++17), `python3`, `libpng-dev` and `libreadline-dev` |
| the V32DOS project | `V32DOS-project-YYYYMMDD.zip` |
| the bootstrap archive | `V32DOS-bootstrap-YYYYMMDD.tar.gz`, about 5 MB: the sources of the tool chain (the v32cc compiler, the v32as assembler, the v32sim simulator, the official Vircon32 tools, the optional v32opt). The tool chain is rebuilt from this one file; [BOOTSTRAP.md](../docs/BOOTSTRAP.md) says what is in it |
| the Vircon32 emulator | the official DesktopEmulator, **with the v32io keyboard** (see below) |
| a memory card | made from the emulator's Memory Card menu. A new, blank card is fine |

> [!NOTE]
> **Newcomers:** if someone has already built `V32DOS.v32` for you, skip to [step 2](#step-2-the-emulator). The build is for people who start from the sources.

You do not need `flex`, `bison` or SDL2: the archive carries the generated sources, and a Python stand-in replaces the one tool that wants SDL2 (`wav2vircon`).

## Step 1: build the cartridge

```sh
$ unzip V32DOS-project-20261206.zip -d V32DOS
$ cd V32DOS
$ make bootstrap BOOT=bootstrap/V32DOS-bootstrap-20261206.tar.gz     # about a minute and a half
$ . tools/env.sh                                                    # note the dot
$ make full                                                         # a few seconds
...
bin/V32BIOS.v32 written (V32DOS 20261206-dev linked in)
```

What each line does:

1. `make bootstrap` unpacks the sources into `toolchain/src/` and builds the tools into `toolchain/bin/`: the compiler `v32cc`, the assembler `v32as`, the packer `packrom`, the simulator `v32sim` and the rest. Nothing is installed outside the project directory.
2. `. tools/env.sh` puts `toolchain/bin` on your `PATH`. It must be *sourced* (the dot), and again in every new shell.
3. `make full` builds the host tools, the modules (every command that is a program), the cartridge, and the BIOS.

The products are in `bin/`:

| file | what |
|---|---|
| `V32DOS.v32` | the cartridge: always needed |
| `V32BIOS.v32` | the optional companion BIOS |

> [!TIP]
> Check the build with the project's own tests: `sh tests/run.sh` types 18 sessions at the cartridge in v32sim and compares the screen with the saved ones. Every line should say `pass`:
>
> ```text
> pass session01
> pass session02
> ...
> pass session18
> ```

## Step 2: the emulator

Install the official Vircon32 emulator from the [ComputerSoftware releases](https://github.com/vircon32/ComputerSoftware/releases) the usual way. V32DOS needs two things from it that the stock emulator does not have, and one it does.

**A keyboard.** V32DOS reads a **`v32kbd`**: a keyboard that appears as a gamepad on one of the four ports, a device defined by the v32io project. There are three ways to have one:

| way | what to do |
|---|---|
| the fork | use the `v32io` branch of [wedge1020/ComputerSoftware](https://github.com/wedge1020/ComputerSoftware/tree/v32io): it is the stock emulator with the patches already applied |
| patch it yourself | apply the v32io project's `emulator/v32io/v32io.patch` to the stock ComputerSoftware sources: from the `ComputerSoftware/` directory, `patch -p0 --dry-run < v32io.patch` to check, then `patch -p0 < v32io.patch`, then build the DesktopEmulator with CMake |
| real hardware | the v32io project's RP2350 USB adapter makes a USB keyboard look like a `v32kbd`; it works with the stock emulator and with a real console |

**The memory card mailbox** (optional, for host disks, [chapter 15](README.md#reading-order)): the `v32dev` patch, from the same project. You do not need it now.

**A way to use the BIOS you choose** (optional, for V32BIOS): the stock emulator reads its start-up BIOS from `Config-Settings.xml`; the project's [emulator/](../emulator/README.md) directory has a patch that adds a BIOS menu. Without it you copy the BIOS into the emulator's `Bios` folder: `make bios-install EMU=$HOME/Vircon32/Emulator` does the copy.

> [!IMPORTANT]
> Do not run a host tool such as `v32mem` on a card file that an emulator has open. The emulator does not notice changes made outside and will write its own copy over yours.

## The keyboard

A `v32kbd` reports only *presses and releases*; V32DOS makes the repeats itself (a held key repeats after 24 frames and then every 3). To enable one in the emulator, choose **`v32kbd`** under the **Gamepad** menu for the port you want. It is a different device from the emulator's own `keyboard`: only one of the two can be on at any time, on any port.

V32DOS expects the keyboard on **port 2**. A word on numbering: the emulator's menus call the four ports *Gamepad 1* to *Gamepad 4*, but software, from the assembly language of the console to V32DOS's `KBD` command, counts them **0 to 3**. So port 2 is the menu's **Gamepad 3**; the `KBD` command shows both. It says where V32DOS is looking and whether anything answers:

```text
MEM2:\>kbd
v32kbd device on gamepad port 2 (Gamepad 3): connected
Change it with: KBD 0-3
```

`KBD 0` to `KBD 3` change the port until the next restart. (The built-in default is `DOS_KBD_PORT` in `V32DOS.c`.)

The keys that matter from the first minute:

| key | does |
|---|---|
| ENTER | run the line you typed |
| **Up arrow** | recall the previous command |
| **ESC** | clear the line you are typing |
| **Ctrl-C** | stop a running program (BASIC between two lines, `TYPE` at the end of a line); at the prompt it clears the line |
| **F1**, **ESC** in `EDIT` | save, the save-and-quit menu |

Without a `v32kbd` you can still type with a gamepad and an on-screen keyboard, but BASIC's `INKEY$` needs the real keyboard.

## Step 3: start it

1. Start the emulator. Choose the `v32kbd` for **Gamepad 3** in the Gamepad menu (that is port 2 to V32DOS).
2. **Insert the memory card** from the Memory card menu. A blank one is fine; V32DOS formats it for you ([chapter 3](03-first-boot-and-setup.md)).
3. **Load the cartridge**: `bin/V32DOS.v32`, from the Cartridge menu.
4. Power on.

With the stock BIOS you will see its logo for a few seconds, and then the first screen of V32DOS. With a blank card it asks whether to run SETUP; with a card that has been prepared it shows the boot report and the prompt. Both are the subject of [chapter 3](03-first-boot-and-setup.md).

> [!NOTE]
> **Advanced:** to start with V32BIOS instead, copy `V32BIOS.v32` where the emulator looks for BIOSes and select it. The BIOS then shows its own power-on screen (memory count, the devices it found); `DEL` or `Ctrl+S` opens its SETUP, `F8` or `Ctrl+B` the boot menu. With the default boot order the cartridge starts first. See [chapter 26](README.md#reading-order).

## Running headless in v32sim

The tool chain you built includes **v32sim**, a simulator with a text interface. It runs the same cartridge on the same console logic, with no window, and it can **type on the keyboard for you**. This is how every screen in this series was made, and how V32DOS tests itself.

You need a card file first. `v32mem` makes and fills them (give it a *path*, with a slash: a bare name is looked up in the emulator's `cards/` directory):

```sh
$ bin/v32mem format ./card.memc
Formatted ./card.memc as a V32DOS disk (word-addressed): 233256 free words
```

A **session** is a text file with one command per line; the helper `v32sim-session.py` turns it into a script for v32sim that types each line, waits for the prompt to come back, and prints the screen:

```text
ver
```

```sh
$ python3 -I toolchain/src/v32sim/tools/v32sim-session.py \
      --prompt-symbol dos_print_prompt --file hello.cmd hello.txt
$ v32sim -q --batch -x -B toolchain/bin/StandardBios.v32 --fast -M card.memc \
      --symbol-file=obj/V32DOS.asm.sym --cart-c-debug=obj/V32DOS.vbin.debug \
      --fixed-clock bin/V32DOS.v32 < hello.cmd
```

```text
V32DOS Version 20261206-dev
A DOS for the Vircon32 fantasy console
Boot device: MEM:

MEM:     memory card, 233,256 words free
RAM:     RAM disk, 118,568 words free, lost at power off
CART:    cartridge, read-only, 76 file(s)
BIOS:    not present (no V32BIOS)

Keyboard: v32kbd device on gamepad port 2
Command interpreter: C:\COMMAND.COM

MEM:\>ver

V32DOS Version 20261206-dev
Vircon32 Disk Operating System
Keyboard through v32io (v32kbd)
Devices: MEM: (MEM2:-MEM8:) memory card, R: RAM disk, C: cartridge,
D: (DISK:-DISK8:) host disks (V32DEV.SYS),
B: BIOS ROM disk (needs V32BIOS: not present)
MEM:\>
```

(v32sim also prints two `[breakpoint]` lines on its error stream; they say it reached the prompt.) The first screen is what the cartridge printed at boot; the second is after `ver`. `--prompt-symbol dos_print_prompt` tells the helper to wait until the kernel reaches its prompt routine rather than guess a time.

The syntax of a session (`{TEXT}` to wait for a question, `~keys` to type without ENTER, `@run N` to let frames pass, `=TEXT` to check the screen) is in the header of `v32sim-session.py`, and [chapter 28](README.md#reading-order) uses it properly. The project's regression test, `tests/run.sh`, is the same thing with 18 session files and their saved screens in `tests/golden/`.

> [!NOTE]
> **Students and teachers:** a session file is a good way to hand in a lab. It is plain text, it runs without a window, and its output is the grade: part VI's labs are written that way.

## A checklist

You are ready for the next chapter when all of these are true:

- [ ] `v32cc --version` prints `v32cc 2026...` (the tool chain is on the `PATH`)
- [ ] `bin/V32DOS.v32` exists
- [ ] `sh tests/run.sh` passes every session (if you built it)
- [ ] the emulator shows a `v32kbd` on Gamepad 3 (port 2) and a memory card is inserted
- [ ] after power on you see the V32DOS banner, and the keys you type appear

## Troubleshooting

| you see | it means |
|---|---|
| keys do nothing | no `v32kbd` on that port: `KBD` says which; `KBD 0`..`KBD 3` tries another, or use the on-screen keyboard |
| the BIOS screen of V32BIOS says "No bootable device" | none of the devices in the boot order can start: insert the cartridge, or choose `BIOS:` in the boot menu |
| `make full` stops at a compiler error | the tool chain and the project are from different dates: use the bootstrap archive that came with the project zip |
| `make bootstrap` cannot find a library | `libpng-dev` or `libreadline-dev` is missing |
| `v32mem` says it cannot write `.../cards/NAME.tmp` | you gave a bare name: write `./NAME.memc` |
| a card file looks empty to the emulator after you changed it from the host | the emulator had it open ([the warning above](#step-2-the-emulator)) |

## Try it

1. **Everyone.** Get to the banner. Press the keys `v`, `e`, `r`, ENTER and read what comes back. Then press the up arrow and ENTER.
2. **Newcomers.** Type `kbd`. Which port does it say, and does it say *connected*?
3. **Programmers.** Run the headless example above with a second line in `hello.txt`: `dir`. Where does the listing appear?
4. **Advanced.** Run `sh tests/run.sh 3` (one session). Open `tests/session03.txt` and `tests/golden/session03.txt`: what does the golden file hold that the session file does not?

Next: [first boot and SETUP](03-first-boot-and-setup.md).

---

← [1. Introduction](01-introduction.md) · [Index](README.md) · [3. First boot and SETUP](03-first-boot-and-setup.md) →
