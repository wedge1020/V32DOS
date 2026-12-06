# V32BIOS

A BIOS for the Vircon32 console that presents itself the way a PC BIOS of
the Award era does:  a POST screen with a memory  check, `DEL` / `CTRL+S`
for SETUP, `F8` /  `CTRL+B` for a boot menu, a blue  SETUP utility with a
two-column menu,  and a boot-device order.  It is written in  plain C for `v32cc -b`
(it was C++ for the v32c++ transpiler until 2026-10-25; `../attic/v32bios-cxx-sources.tar.gz` has those sources). The logo and the
drawing style follow `debuggerBIOS-ng`. The old classes are structs with functions named after them: `Bios::post()` is `bios_post (&bios)`.

## What it does

**POST** (`src/post.c`)

1. The V32BIOS logo, name and the Vircon32 wordmark, alone for a moment.
2. The **memory check**, 0 to 4096 kW, counted up on screen. It really tests RAM (`src/memtest.c`): patterns
   `0x55555555` / `0xAAAAAAAA` over every 1 kW block, an address-in-address test in FULL mode, and every
   block left zeroed. The BIOS's own storage (bottom 1 kW, top 4 kW) is tested without being destroyed.
   `ESC` (or gamepad X/B) skips it. A failure is reported with the address, the expected and the found value,
   gets its own beep and holds POST until `ENTER`.
   While it runs, a steady, quiet **tick** sounds.
3. The device list, a line at a time: CART: (with ROM size, textures, sounds), MEM: (card label, or "blank"),
   the four gamepad ports, the v32io keyboard, and the boot order.
4. The **POST beep**, then the boot delay ("Booting from CART: in 1 ..."), then the handover.

`DEL`,  `CTRL+S` or  gamepad  START  asks for  SETUP;  `F8`, `CTRL+B`  or
gamepad Y for the boot menu. They can be pressed at any time during POST;
they are acted on once the memory test is over (or skipped).

**SETUP** (`src/setup.c`): cursor keys to  navigate; `ENTER` on a value
opens  a list,  `LEFT`/`RIGHT` or  `+`/`-`  change it,  `ESC` or `BACKSPACE` (or gamepad B/X) goes  back,
`F6`/`F7` load failsafe/optimized defaults, `F10` saves and exits.

| page | contains |
|------|----------|
| Standard Features | the date and time (live; the console's clock is read only), date/time format, what is plugged in |
| Advanced BIOS Features | quick POST, memory test (Full / Quick / Disabled), boot delay |
| Boot Devices | the first to fourth boot device, each `CART:`, `MEM:`, `BIOS:`, `DISK:` or none (the optimized order is CART, MEM, BIOS, DISK) |
| Sound Settings | volume, POST beep, memory test tick, startup chime, hard drive sounds (spin-up at power on, a rattle when the card or a host disk is read or written) |
| Integrated Peripherals | v32io keyboard on/off and port, gamepad navigation, key repeat rate |
| Hardware Monitor | CPU speed, cycles used this frame, uptime, RAM, cartridge, memory card, gamepads, date |
| Input Device Test | the latest keyboard event and every control of the four gamepads |

**Boot** (`src/boot.c`): the boot menu  lists CART: and MEM: (grey when
empty) and "Enter  SETUP". The cartridge is started with  RAM zeroed (but for BOOTINFO words 0 and 1: capabilities and the boot device, V32DOS `docs/BOOT.md`), the
sound channels and drawing  state reset, and SP/BP at the  top of RAM. If
nothing boots, a "No bootable device" screen waits for a cartridge, which
then starts by itself. **MEM: boots the boot image of a partitioned V32DOS card**
(card layout v4, `docs/BOOT.md`; installed with v32DOS's `SYS` or `v32mem sys`):
the BIOS checks the card header, the boot sector and the image's checksum, loads
the image (a relocatable module goes to 0x1000, its globals right behind it, every
address relocated) and starts it as it starts a cartridge. A card without a boot
sector, without an image or with a damaged one is skipped, and the "No bootable
device" screen says which ("no boot sector", "no boot image", "boot image is damaged").

**Error screen** (`src/error.c`): the  hardware error handler shows the
error name and R0-R3.

v32dev: boot device DISK: (a host disk served by v32dev, read through the mailbox on the memory card), a POST line, status
rows in SETUP and a **v32dev Host Disks** page. Read only; docs/BOOT.md.

## Input

The v32io  keyboard (`v32kbd`) is  read from  a gamepad port  (default 2, which
the emulator calls "Gamepad 3"; configurable); gamepads work  too (START = Enter/SETUP, A =  Enter, B/X =
Esc, Y = boot menu, L/R = `-`/`+`). Held keys repeat at the SETUP rate.

## Build

    make            # bin/V32BIOS.v32  (the whole chain with the V32DOS project in ..: modules, ROM volume, BIOS, kernel)
    make plain      # the BIOS alone, with the ROM volume and kernel as last made
    make install    # copy it to $(EMU)/Bios (EMU defaults to /usr/local/Vircon32/Emulator)
    make version V=1.01   # show / set the BIOS version (inc/config.h BIOS_VERSION; stamps V32BIOS.c's #version)
    make archive    # V32BIOS-project.zip

(From the V32DOS project's base directory, `make bios`, `make full` and `make bios-install` do the same.)

Needs   `v32cc`,   `v32as`,   `packrom`,   `png2vircon`   and
`wav2vircon` in  the PATH (`v32cc -b` and `v32as -b` do the compiling and assembling). Optional debugging  hooks in `inc/config.h`:
`MEMTEST_FAULT_AT` (pretend a word is bad to see the failure path).

## Layout

    V32BIOS.c        main file: #includes and main()
    inc/               declarations (config, defines with all texture regions, settings, ...)
    src/               definitions (POST, SETUP, boot, memtest, input, sound, ui, regions, error)
    assets/            BiosTexture.png, BiosSound.wav (stock sound + added cells)
    tools/             mksound.py (builds the sound), check_regions.py (verifies the regions),
                       kbdscript.py (v32kbd events for v32shot)
    docs/              TEXTURE.md, SOUND.md, BOOT.md
    tests/             scripts and carts for the headless tools (see tests/README.md)

## Notes and limits

* A BIOS has **no safe globals** (the memory test wipes the bottom of RAM), so everything lives in one `Bios`
  object on the stack, and string tables are `switch` statements.
* **Settings are kept on the memory card**, in the settings block (words 24-87) of a partitioned V32DOS card
  (`docs/BOOT.md`): read at power-on, written by SETUP's "Save" (the question says "SAVE to the memory card"). With
  any other card, or none, they live in RAM and last until power-off. An unusable block (wrong magic, version or
  checksum) is ignored, and a value that is not one of a setting's choices keeps its default.
* The memory test takes about 3.5 s in FULL mode; QUICK takes about a second.
* The sounds were designed from the numbers and could only be checked by their wave data here, not by ear.
