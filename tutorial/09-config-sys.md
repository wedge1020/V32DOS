# 9. CONFIG.SYS

**Readers:** system builders (all of it). Newcomers can stop after [What it is](#what-it-is) and [Reading the one SETUP wrote](#reading-the-one-setup-wrote): you will not need to change it often. Programmers and advanced users: the notes on drivers and on `BOOT=`.

`CONFIG.SYS` is the file that **configures the system before it starts**. It loads drivers, makes RAM disks, says where commands are looked for and which volume you land on. [Chapter 3](03-first-boot-and-setup.md) had SETUP write one for you; this chapter reads it line by line, and shows each line working.

## Contents

- [What it is](#what-it-is)
- [Reading the one SETUP wrote](#reading-the-one-setup-wrote)
- [The lines it understands](#the-lines-it-understands)
- [REM and comments](#rem-and-comments)
- [DEVICE= : drivers](#device--drivers)
- [DEVICE= : the default drive](#device--the-default-drive)
- [RAMDISK=](#ramdisk)
- [PATH=](#path)
- [SHELL=](#shell)
- [HDDSOUND=](#hddsound)
- [BOOT=](#boot)
- [What an error looks like](#what-an-error-looks-like)
- [Editing it safely](#editing-it-safely)
- [Try it](#try-it)

## What it is

`CONFIG.SYS` is an ordinary text file, `CONFIG.SYS`, in the **root of the boot device**: `MEM:` when a prepared card is in the slot, otherwise the cartridge's own `C:`. The system reads it **first**, before it prints the list of drives and before `AUTOEXEC.BAT` runs. That ordering is the whole point: a driver has to be loaded before the volume that needs it can be used, and `CONFIG.SYS` is where drivers are loaded.

The file is read once, at start-up. Changing it does nothing until the next restart. A line is one setting. Case does not matter.

> [!NOTE]
> **Where the boot device is.** With the layout of chapter 3 the boot device is `MEM:`, the small word-addressed volume, so `CONFIG.SYS` is `MEM:\CONFIG.SYS`, **not** on `MEM2:` where the commands and your files are. This surprises everyone once. `TYPE MEM:\CONFIG.SYS` works from anywhere; so does `EDIT MEM:\CONFIG.SYS`.

## Reading the one SETUP wrote

For the two-volume layout:

```text
MEM2:\>type mem:\config.sys
REM V32DOS configuration, written by SETUP.
DEVICE=BYTEADDR.SYS
DEVICE=MEM2:
```

Three lines:

1. a comment;
2. `DEVICE=BYTEADDR.SYS` loads the byte-addressing driver. Without it, `MEM2:` cannot be read, because that volume stores four characters to a word;
3. `DEVICE=MEM2:` makes `MEM2:` the **default drive** once the boot is done, which is why the prompt says `MEM2:\>`.

With a compressed third volume the file has one more line:

```text
REM V32DOS configuration, written by SETUP.
DEVICE=BYTEADDR.SYS
DEVICE=SPACESAVE.SYS
DEVICE=MEM2:
```

The cartridge carries its own `CONFIG.SYS`, with explanations, as a model to copy. It is what the system reads when there is no prepared card:

```text
CART:\>type c:\config.sys
REM V32DOS configuration, read at every boot from the boot device.
REM Copy this file to MEM:\ and edit it there.
REM
REM DEVICE=<device>: names the default device after boot:
DEVICE=MEM:
REM
REM SHELL=<file> names the command interpreter (default COMMAND.COM).
REM
REM DEVICE=V32DEV.SYS makes a DISK: (D:) of every block channel of the v32dev
REM mailbox in the card's last 16384 words: a file of the host computer (see
REM docs/V32DEV.md). It costs nothing when there is no mailbox.
REM
REM DEVICE=BYTEADDR.SYS turns on byte addressing: volumes of four bytes
REM to a word, four times the room (FORMAT /B makes one; RAM disks are
REM made so). Add /MEM or /RAM to serve only one of them. See
REM C:\BYTEADDR.TXT.
DEVICE=BYTEADDR.SYS
REM
REM DEVICE=SPACESAVE.SYS lets V32DOS use compressed volumes of the
REM memory card (FORMAT MEM2: /S makes one; not the boot volume).
REM DEVICE=SPACESAVE.SYS
```

Read it as a menu: every line that starts with `REM` is a comment, and the lines that are not comments are the two that are switched on (`DEVICE=MEM:` and `DEVICE=BYTEADDR.SYS`).

## The lines it understands

| line | does |
|---|---|
| `REM text` | a comment (so is a line that begins with `;`) |
| `DEVICE=driver [arguments]` | loads a driver |
| `DEVICE=drive:` | makes that drive the default one after boot |
| `RAMDISK=[name,]size` | makes a RAM disk |
| `PATH=dir;dir;...` | sets where commands are looked for |
| `SHELL=file` | names the command interpreter |
| `HDDSOUND=ON` or `OFF` | the hard-drive noise when the card is used |
| `BOOT=drive:` | carries the boot on to another drive |

Blank lines are fine. An unknown line is reported and skipped (see [What an error looks like](#what-an-error-looks-like)); one bad line never stops the rest.

## REM and comments

```text
REM This is a comment
; so is this
```

Use them. A `CONFIG.SYS` with a one-line reason above each setting is a file you can understand a year later.

## DEVICE= : drivers

A **driver** is a loadable program that teaches the system something new. The three that come with V32DOS:

| driver | what it does |
|---|---|
| `BYTEADDR.SYS` | byte addressing: volumes that hold four characters to the word. Arguments `/MEM` and `/RAM` limit it to the memory card or to RAM disks |
| `SPACESAVE.SYS` | compressed volumes of the memory card |
| `V32DEV.SYS` | host disks (`DISK:`): files on your computer, through the emulator |

When a driver loads, the start-up report says so (`BYTEADDR.SYS is loaded for MEM: RAM: DISK:`). A name with a path (`DEVICE=M:\DRIVERS\FOO.SYS`) is looked for exactly there, which is how you load a driver of your own ([chapter 21](README.md#reading-order)). `DEVICEHIGH=` is accepted and does the same as `DEVICE=`: there is no "high memory" to put it in.

> [!NOTE]
> **Advanced:** a volume that needs a driver which has not loaded is not broken, only **locked**. The boot report says so (chapter 12 shows the screen), and typing the driver's command (`BYTEADDR ON`) unlocks it for the rest of the session. `CONFIG.SYS` is read even from a locked boot volume, since the line that unlocks it is in that very file.

## DEVICE= : the default drive

`DEVICE=` followed by a **drive name** (`MEM2:`) is a different line with the same keyword, a leftover of how the file began. It names the drive you are on when the prompt appears. With no such line, the default is the boot device. SETUP writes it so you land where the commands are.

## RAMDISK=

A **RAM disk** is a drive made of memory: fast, and gone at power off. `RAM:` always exists; this line changes its size or makes more:

```text
RAMDISK=256K
RAMDISK=RAM2,64K
```

A bare size resizes `RAM:`. With a name and a comma it makes that one (`RAM1:` to `RAM7:`); a size of 0 takes a named disk away again. Sizes are in **words**, with a `K` (1024) or `M` suffix. After adding `RAMDISK=RAM2,64K` and restarting, the boot report lists it:

```text
RAM:     RAM disk, 510,368 bytes free, lost at power off
RAM2:    RAM disk, 248,224 bytes free, lost at power off
```

and the `MEM` and `RAMDISK` commands show it ("RAM disks (taken from the heap)"):

```text
MEM2:\>ramdisk
  RAM: 131,072 words
  RAM2: 65,536 words
```

The memory comes out of the **heap**, the pool every program uses, so a very large RAM disk leaves less for programs. `MEM` shows both numbers. Chapter 15 is about RAM disks in more depth.

## PATH=

```text
PATH=MEM2:\DOS;C:\DOS
```

The directories searched for a command, separated by semicolons. The `PATH` command does the same at the prompt; the difference is that this one is set before `AUTOEXEC.BAT`. A card that holds the BIOS volume can add it: `PATH=MEM2:\DOS;B:\DOS;C:\DOS`. The last-resort `C:\DOS` is searched whatever the path says. [Chapter 10](10-autoexec-bat-and-the-path.md) is about the path.

## SHELL=

```text
SHELL=MEM2:\MYSHELL.COM
```

Names the **command interpreter**, the program that reads what you type. The default is `COMMAND.COM` in the root of the boot device, then `C:\COMMAND.COM`. A shell file must begin with the line `V32COM SHELL`; if the one named is bad, the system says so and carries on with `C:\COMMAND.COM`, as chapter 12 shows. Almost nobody needs this line.

## HDDSOUND=

```text
HDDSOUND=OFF
```

V32DOS plays the sound of a hard drive spinning up and rattling when the card is used, a joke that is also useful, since you hear when it is busy. `OFF` silences it, `ON` is the default.

## BOOT=

```text
DEVICE=V32DEV.SYS
BOOT=D:
```

`BOOT=` carries the boot **on to another drive**. When `CONFIG.SYS` is finished, that drive becomes the boot device, *its* `CONFIG.SYS` is read, and then its `AUTOEXEC.BAT` and shell are used. A `BOOT=` in that second file is ignored (no chains of chains), and only the first `BOOT=` of the first file counts. If the drive is not ready, the line says so and the boot stays where it was. The usual use is to start from a small volume on the card and continue from a **host disk**, a volume image on your computer: chapter 15.

## What an error looks like

An unrecognized line is printed and skipped, at the top of the start-up report:

```text
V32DOS Version 20261206-dev
A DOS for the Vircon32 fantasy console
Unrecognized command in CONFIG.SYS:
  FROBNICATE=yes
BYTEADDR.SYS is loaded for MEM: RAM: DISK:
Boot device: MEM:
```

It scrolls off the screen with the rest of the report on a system whose `AUTOEXEC.BAT` prints a lot, so after editing `CONFIG.SYS`, restart and look at the **top** of what appears. `RAMDISK=` and `DEVICE=` report their own problems in the same place (`RAMDISK= does not name a RAM disk`, `RAMDISK= needs a size`, `DEVICE= needs a driver or a device name`). A file longer than its limit says `CONFIG.SYS is too long: the rest is ignored`.

## Editing it safely

1. **Copy first.** `copy mem:\config.sys mem:\config.old`.
2. **Edit** with `EDIT MEM:\CONFIG.SYS`, change one thing at a time, and save.
3. **Restart** (power off and on, or the emulator's reset) and read the start-up report from the top.
4. If something is wrong, you can fix it from the prompt, because the system always gets to a prompt: with a card whose `CONFIG.SYS` is damaged, the worst case is landing on `MEM:` with a locked volume, and [chapter 12](12-when-the-boot-goes-wrong.md) shows how to fix that in one command.

Do not edit `C:\CONFIG.SYS`: it is read-only, and it is the safety net.

## Try it

1. **Everyone.** Read your own `CONFIG.SYS` and say what each non-comment line does.
2. **System builders.** Add `RAMDISK=RAM2,64K`, restart, and find `RAM2:` in the start-up report. Then add `RAMDISK=RAM2,0` and see it go.
3. **System builders.** Add a nonsense line, restart, and find the message. Where is it on the screen?
4. **Programmers.** `HDDSOUND=OFF` is a setting; `PATH=` is a setting. Both are handled inside the kernel, not in a loadable driver. Why would a driver be the wrong place for `PATH=`?
5. **Advanced.** What would happen if `DEVICE=MEM2:` came *before* `DEVICE=BYTEADDR.SYS` in the file? (Think about what the default-drive line needs: it is applied after the whole file has been read.)

Next: [AUTOEXEC.BAT and the PATH](10-autoexec-bat-and-the-path.md).

---

← [8. Batch files](08-batch-files.md) · [Index](README.md) · [10. AUTOEXEC.BAT and the PATH](10-autoexec-bat-and-the-path.md) →
