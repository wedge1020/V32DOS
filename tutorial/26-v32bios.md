# 26. V32BIOS

**Readers:** system builders, maintainers and advanced users. V32BIOS is the companion to V32DOS: a BIOS for the console that looks and behaves like a PC BIOS of the 1990s, and that carries a copy of V32DOS inside it. You do not need it to use V32DOS; this chapter is what you get when you do.

## Contents

- [What it is, and why](#what-it-is-and-why)
- [Starting with V32BIOS](#starting-with-v32bios)
- [POST](#post)
- [The boot menu and the boot order](#the-boot-menu-and-the-boot-order)
- [SETUP](#setup)
- [Where the settings live](#where-the-settings-live)
- [The `B:` drive](#the-b-drive)
- [Boot images](#boot-images)
- [When nothing boots](#when-nothing-boots)
- [Try it](#try-it)

## What it is, and why

The console's own BIOS shows a logo and starts the cartridge: that is all it needs to do. A BIOS that does more can make the console feel like a computer:

- a **power-on self-test** that really tests the memory;
- a **boot order**, so that the console can start from the cartridge, the memory card, the BIOS itself, or a host disk;
- a **setup utility** to change those choices, and a few more, such as the volume and the keyboard port;
- a **read-only volume**, `B:`, with a complete V32DOS on it, so that a console with *no cartridge* can still reach a prompt.

V32BIOS is written in plain C for the same compiler as V32DOS. The pictures of this chapter are its real screens.

## Starting with V32BIOS

`make full` ([chapter 27](27-building-and-changing-v32dos.md)) builds `bin/V32BIOS.v32` with the V32DOS kernel linked into it. To use it, copy it where the emulator looks for BIOSes and select it in the emulator's settings ([chapter 2](02-getting-it-running.md) has the way). On the next start the console shows V32BIOS's screen, not the stock logo.

> [!NOTE]
> **System builders:** nothing in V32DOS needs V32BIOS. A cartridge works under either BIOS, and the stock one is the one the test suite uses by default. What you gain is `B:`, the boot menu, and settings that are kept.

## POST

POST, the power-on self-test, runs first, and while it runs the screen fills in a line at a time:

![V32BIOS POST: the memory test passed, and the devices it found](img/bios-post.png)

1. The logo and the BIOS name and version, then the **memory test**, counted up from 0 to 4096 kW on the screen. It really tests: the patterns `0x55555555` and `0xAAAAAAAA` over every block, an address-in-address test in the full mode, and every block left zeroed. A failure is reported with the address, the value expected and the value found, with a beep of its own, and POST waits for Enter. A steady quiet tick sounds while it runs. The full test takes about 3.5 seconds, the quick one about one.
2. **The device list**, one line at a time: the cartridge (its ROM size and how many textures and sounds), the memory card (its label, or `None` as in the picture), the BIOS's own ROM volume, the four gamepad ports (here `1:Pad`, and `3:Kbd` for the keyboard), and the `v32io` keyboard.
3. The **POST beep**, then a short countdown, then the hand-over to whatever boots.

Two keys act on the way. **Del** or **Ctrl+S** asks for SETUP, **F8** or **Ctrl+B** for the boot menu. (On a gamepad, Start and Y.) Both are acted on when the memory test is over, or when you press **Esc** to skip it.

## The boot menu and the boot order

F8 shows the devices that could boot:

![the V32BIOS boot menu](img/bios-bootmenu.png)

Grey lines are devices with nothing to boot: here the memory card is empty and there is no host disk. The BIOS lists `BIOS:` as "V32DOS (ROM)": the kernel inside V32BIOS itself.

The **order** in which the BIOS tries them when you press nothing is a setting, with four slots and the choices `CART:`, `MEM:`, `BIOS:`, `DISK:` or none. The order it ships with is **CART, MEM, BIOS, DISK**: the cartridge first, then the card, then the BIOS's own copy of V32DOS, then a host disk. Two cases show why that order is useful:

- with a cartridge in, it boots the cartridge, as the stock BIOS would;
- with **no cartridge**, the BIOS carries on down the list and starts `B:`'s V32DOS: a console with only a card gets a working prompt.

If nothing at all can boot, the BIOS shows a "No bootable device" screen and waits for a cartridge, which then starts by itself.

## SETUP

SETUP is the blue utility, in two columns:

![the Advanced BIOS Features page of SETUP](img/bios-setup.png)

Cursor keys move, **Enter** on a value opens its list, **Left/Right** or **+/-** change it, **Esc** or Backspace goes back, **F6** and **F7** load the failsafe and the optimised defaults, and **F10** saves and leaves. The help text for the line is at the bottom. The pages:

| page | what it holds |
|---|---|
| Standard Features | the date and time (the console's clock is read-only, so this one is for display), the formats, what is plugged in |
| Advanced BIOS Features | quick POST, the memory test (full, quick or disabled), the boot delay |
| Boot Devices | the four boot slots |
| Sound Settings | the volume, the POST beep, the memory-test tick, the startup chime, the **hard drive sounds** (a spin-up at power on and a rattle when the card or a host disk is read or written) |
| Integrated Peripherals | the `v32io` keyboard on or off and its port, gamepad navigation, the key repeat rate |
| Hardware Monitor | the CPU speed, cycles used this frame, uptime, RAM, cartridge, card, gamepads, date |
| Input Device Test | the latest keyboard event and every control of the four gamepads |

The drive sounds are V32DOS's too: V32BIOS tells it (through the same message in the last word of RAM as [chapter 24](24-how-v32dos-works.md#stop-1-power-on) described) whether the setting is on, so turning the sounds off in SETUP silences V32DOS as well.

## Where the settings live

A BIOS keeps its settings somewhere that survives power off. V32BIOS keeps them on the **memory card**, in a **settings block**: words 24 to 87 of a *partitioned* V32DOS card ([chapter 13](13-partitions-volumes-and-care.md)). SETUP's "Save" writes the block, and the question says "SAVE to the memory card". The block is checked at power on: a wrong magic, version or checksum is ignored, and a value that is not one of a setting's choices keeps its default. Settings that this BIOS does not know about (other systems use words of the same block) are kept when it saves.

With any other card, or none, the settings live in RAM and last until power off. A partitioned card has room for the boot sector and for these; a plain one does not.

## The `B:` drive

`B:` is a read-only volume inside the BIOS ROM: an install disk of its own, with the commands that fit. It exists only with V32BIOS. Listed under it:

```text
MEM2:\>dir b:\

 Volume in BIOS: is V32BIOS ROM DISK
 Directory of BIOS:\

.                   <DIR>
..                  <DIR>
DOS                 <DIR>
EXAMPLES            <DIR>
AUTOEXEC.BAT              123 bytes
BYTEADDR.SYS            9,688 bytes
BYTEADDR.TXT            1,861 bytes
COMMAND.COM                13 bytes
CONFIG.SYS                 60 bytes
HELP.TXT                1,404 bytes
README.TXT              1,946 bytes
SETUP.COM              75,496 bytes
SPACESAVE.SYS          26,280 bytes
V32DEV.SYS             22,724 bytes

     10 file(s) 139,595 bytes
     4 dir(s)
     0 bytes free
```

`B:\EXAMPLES` has the BASIC and assembly examples that the earlier chapters used (`BAS` and `ASM`); `B:\DOS` has the commands, `ZM.COM`, `KEYS.COM`, `ASM.COM` and the others. What is **not** on `B:` is `CC.COM`: it is bigger than the room the BIOS has for a volume ([chapter 22](22-cc-compiling-c-on-the-console.md)).

There is a limit to how much can go in. The BIOS image has a window of **393,216 words**; the volume and the kernel together must fit, and the build **refuses above 90%** of it. (On the build of this chapter `make bios` reported the BIOS at 207,075 words and everything at 44% of the window.) That is why anything added to `B:` has a cost, and why a big command lives only on the cartridge.

The kernel inside V32BIOS has no modules of its own baked in; the modules are the files of `B:\DOS`, and the shell looks there after `PATH`.

## Boot images

The BIOS can also boot a **boot image**: code on the card, or on a host disk, that runs with nothing under it. A card that has been partitioned has a boot sector, at word 88, which the BIOS checks (its magic, its size, a checksum) before it loads the image and starts it as it would start a cartridge. A relocatable image goes to address 0x1000, its globals right behind it, every address fixed; a card without a boot sector, without an image, or with a damaged one is skipped, and the "No bootable device" screen says which: "no boot sector", "no boot image" or "boot image is damaged".

Images are built with `v32mod -b` ([chapter 21](21-modules-and-the-system-api.md)) and installed with V32DOS's `SYS` command, or on the host with `v32mem sys`. `BOOTDEMO.SYS` is the small one that comes with V32DOS; it exists to show that the mechanism works, and halts after writing five numbers into memory.

A **host disk** can hold one too, in a boot image area of the partitioned disk image, and the BIOS can boot from it: `DISK:` in the boot menu ([chapter 15](15-ram-disks-and-host-disks.md) has the host disks themselves).

## When nothing boots

| screen | meaning |
|---|---|
| "No bootable device" | nothing in the order could start. Insert a cartridge: it starts by itself. |
| "no boot sector" | the card has V32DOS's layout but not a partitioned one |
| "no boot image" | a partitioned card with no image installed (`SYS`) |
| "boot image is damaged" | the checksum of the image does not match |
| the error screen | the hardware raised an error: it shows the error name and `R0` to `R3` |

If SETUP's changes are lost on every start, the card is not partitioned (the settings are then in RAM only).

## Try it

1. **Everyone.** Start the emulator with V32BIOS. At POST, press F8 and look at the boot menu. Press Esc to leave it.
2. **Everyone.** Enter SETUP with Del. Turn the drive sounds off, save, and start V32DOS: is it silent? (Check on a partitioned card.)
3. **System builders.** Remove the cartridge. Which device does the BIOS try next, and what do you see?
4. **System builders.** Change the first boot device to `MEM:` and save. With a cartridge and a card both in, which one starts?
5. **Students.** The memory test writes `0x55555555` and `0xAAAAAAAA` to every block. Why those two? (What bit pattern is each?) What kind of fault would they miss that an address-in-address test finds?
6. **Students.** The settings block ends in a checksum. What does the BIOS do if it fails, and why is that safer than using the values?
7. **Maintainers.** Read the build output of `make bios`. How much of the BIOS window is used, and how much would adding `CC.COM` to `B:` need?
8. **Advanced.** The BIOS has no safe globals, because the memory test wipes the bottom of RAM; everything lives in one structure on the stack and string tables are `switch` statements. Read `bios/src/post.c` and find one.

Next: [building and changing V32DOS](27-building-and-changing-v32dos.md).

---

← [25. Labs](25-labs.md) · [Index](README.md) · [27. Building and changing V32DOS](27-building-and-changing-v32dos.md) →
