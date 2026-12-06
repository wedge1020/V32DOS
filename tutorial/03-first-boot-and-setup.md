# 3. First boot and SETUP

**Readers:** everyone. Newcomers: do the whole chapter, it is the one-time installation. System builders: read [Choosing your layout](#choosing-your-layout) closely. Advanced users: see the notes on the one-volume case and [what SETUP wrote](#what-setup-wrote).

The first time V32DOS starts with a blank memory card, it offers to **install itself** with a program called **SETUP**. This chapter walks through it screen by screen. The screens are real: a script typed the answers, and each block is what the console showed at that moment.

## Contents

- [The first screen](#the-first-screen)
- [If you say no](#if-you-say-no)
- [Running SETUP](#running-setup)
- [Choosing your layout](#choosing-your-layout)
- [The plan and the commit](#the-plan-and-the-commit)
- [Optional commands](#optional-commands)
- [Copying](#copying)
- [Restarting](#restarting)
- [What SETUP wrote](#what-setup-wrote)
- [When the card is too small](#when-the-card-is-too-small)
- [Running SETUP again](#running-setup-again)
- [Try it](#try-it)

## The first screen

Power on with the cartridge and a **blank** card (one the emulator just created). V32DOS notices that the card holds no V32DOS volume, so it cannot boot from it, and starts from the cartridge. The prompt shows `CART:\>`, the read-only install disk, and before it a question:

```text
Welcome to V32DOS.
Run SETUP now to install V32DOS on the memory card (Y/N, ENTER = Y)?
```

Everything in SETUP asks like this: the choices in parentheses, and what ENTER alone does. A capital letter or `ENTER = Y` is the default, so you can press ENTER to accept it.

> [!NOTE]
> **Newcomers:** a *volume* is a formatted area of the card; the memory card can be divided into up to eight. A *format* prepares an area to hold files and erases whatever was there. "Install" here means to partition and format the card and copy the commands onto it, so that next time V32DOS can start from the card and your files are kept.

## If you say no

Answer `N`. SETUP ends, a few lines of the startup script run, and you are at the prompt of the cartridge's own disk:

```text
SETUP ended without changes.
ECHO See C:\README.TXT for the full story.
See C:\README.TXT for the full story.
DATE
Current date is 01-01-2026
TIME
Current time is 00:00:15
CART:\>
```

(The lines in capitals are the commands of `AUTOEXEC.BAT`, echoed as they run: chapter 10.) You are in a fully working system. The `CART:` disk is read-only, so nothing you create there survives, but you can run every command from it, try `BASIC`, and run SETUP again whenever you like by typing `SETUP`.

```text
CART:\>dir

 Volume in CART: is V32DOS INSTALL DISK
 Directory of CART:\

.                   <DIR>
..                  <DIR>
CC                  <DIR>
DOS                 <DIR>
INC                 <DIR>
AUTOEXEC.BAT              120 words
BYTEADDR.SYS            9,688 words
BYTEADDR.TXT            1,861 words
COMMAND.COM                13 words
CONFIG.SYS                897 words
HELP.TXT                1,404 words
README.TXT              1,795 words
SPACESAVE.SYS          26,280 words
V32DEV.SYS             22,724 words

     9 file(s) 64,782 words
     5 dir(s)
     0 words free
```

This is exactly what SETUP will copy to the card: the two start-up files, the drivers (`.SYS`), and the directory `DOS` of commands.

## Running SETUP

Answer `Y`. The screen clears and a title bar appears (ESC cancels at any prompt):

```text
  V32DOS SETUP                                                    ESC cancels


Welcome to V32DOS.
Run SETUP now to install V32DOS on the memory card (Y/N, ENTER = Y)? Y

Install source: CART:

SETUP divides the memory card into volumes, formats them, and puts
V32DOS on the first one (MEM:), which is the volume that boots.
Number of volumes (1-8, ENTER = the defaults, ESC to cancel)?
```

**ENTER** takes the **defaults**: no more questions about sizes. On a standard 1 MB card the defaults are the two-volume layout this chapter recommends (a small word-addressed `MEM:` that boots and a byte-addressed `MEM2:` with everything else), because the commands do not fit on a single word-addressed volume; [the end of the chapter](#when-the-card-is-too-small) says why. SETUP shows what it will do, and still asks before it erases the card:

```text
Defaults: the commands do not fit on one word-addressed volume, so two:
  MEM:   16K words, word addressed, boots
  MEM2:  the rest of the card, byte addressed, the commands

EVERYTHING on the memory card will be erased!
Install (Y/N, ENTER = N)? Y
```

If that is all you want, press ENTER now and skip to [Copying](#copying). To see and choose the pieces yourself, type `2`:

```text
Number of volumes (1-8, ESC to cancel)? 2
The volumes share 241,576 words. Sizes are in words, or K (1024 words) or M; at
least 16K. ENTER takes an equal share of what is left.
Word addressing stores a character per word and needs no driver; byte
addressing (BYTEADDR.SYS) stores four, so a volume holds four times as much.
Compression (SPACESAVE.SYS) makes a volume hold 2 to 6 times more, but
the first volume cannot be compressed: it has to be read at boot.

MEM: size?
```

## Choosing your layout

SETUP now asks about each volume in turn, in three questions: **size**, **addressing**, and (for byte volumes) **compression**.

**Size** is in words, or with a suffix `K` (1024 words) or `M` (1024 K). The minimum is 16K. ENTER takes an equal share of what is left, and the last volume takes the rest.

**Addressing** is `W` or `B`:

```text
MEM: size? 16K
  Addressing: W = word, B = byte (ENTER = word)? Word
```

(The first letter is what counts; `Word` is shown here because the capture typed it out.)

**Compression** is offered only for byte-addressed volumes other than the first:

```text
MEM2: size?
  Addressing: W = word, B = byte (ENTER = word)? Byte
  Compression: 2-6 = n:1, ENTER = none? None
```

The design reasons behind the three choices:

| choice | pro | con |
|---|---|---|
| **word** | no driver, the simplest, the only kind the first boot sees | one character per word: a quarter of the capacity |
| **byte** | four times the capacity | needs `BYTEADDR.SYS` loaded by `CONFIG.SYS`; so the volume holding `CONFIG.SYS` cannot be byte addressed |
| **compressed** | two to six times more again | needs `SPACESAVE.SYS`; slower; the first volume cannot be compressed |

Why the first volume must stay simple: at power on, V32DOS reads `CONFIG.SYS` from `MEM:` before any driver has loaded, so `MEM:` must be a kind it can read unaided.

### A layout to start with

The most useful layout for a 1 MB card, and the one used for the rest of this series, is the one just typed: a **small word-addressed `MEM:`** that only boots, and a **large byte-addressed `MEM2:`** that holds the system and your files. When all volumes are answered, SETUP shows the plan and asks where the commands should go:

```text
Plan:
  MEM:  16,384 words, word-addressed
  MEM2:  equal share, byte-addressed

Where do the commands go? Normally on MEM:. Choose a later volume and
MEM: stays a small word-addressed volume that only boots: it holds
CONFIG.SYS and AUTOEXEC.BAT (16K words is plenty), loads the drivers,
and V32DOS itself lives on the volume you choose, byte-addressed or
compressed if you made it so.
Commands on volume 1-2 (ENTER = 1)?
```

Type `MEM2:` (or just `2`):

```text
Commands on volume 1-2 (ENTER = 1)? MEM2:

MEM2: will hold about 886,848 bytes.
The commands need 198,692.
BASIC, ZM and ASM, each if it fits: +143,603 +43,439 +108,895
```

Compare with a word-addressed volume (the one-volume case below): there the commands come to 234,568 *words*. Of that, about 35,900 words are the interpreter and the two drivers, which a boot volume also holds in its root; the 35 commands themselves are about 198,700 words. The same commands on a byte-addressed volume are 198,692 *bytes*, and a byte volume packs four to the word, so they take about 49,700 words of card. That is the whole point of byte addressing: a quarter of the space.

## The plan and the commit

Up to here nothing has been changed. SETUP now says so and asks for the last time:

```text
EVERYTHING on the memory card will be erased!
Install (Y/N, ENTER = N)?
```

Note that the default here is **N**, the one place in SETUP where ENTER does nothing. Type `Y`:

```text
Install (Y/N, ENTER = N)? Y
Partitioning and formatting...
Writing CONFIG.SYS and AUTOEXEC.BAT
```

> [!WARNING]
> This is the one step that **erases the card**. Everything on every volume is gone. If the card holds files of yours, answer `N` (or press ESC) and copy them off first.

## Optional commands

Most commands are small. Three are large, so SETUP asks about each one separately, and only if it fits:

```text
Commands to copy to MEM2:\DOS: 35 files, 198,692 bytes.
Optional, each one on its own: 3 files, 295,937 bytes in all.
MEM2: has 886,848 bytes to use.
BASIC: 143,603 bytes.
Install it (Y/N, ENTER = Y)? Y
ZM (Z-machine games): 43,439 bytes.
Install it (Y/N, ENTER = Y)? Y
ASM (assembler): 108,895 bytes.
Install it (Y/N, ENTER = Y)? Y
```

If you decline, say, `ASM`, that command is simply not copied: the card still works, and you can copy it later from `C:\DOS`.

## Copying

A last confirmation, and the copy:

```text
Copy the commands (Y/N, ENTER = Y)? Y

MKDIR.COM RMDIR.COM ERASE.COM BYTEADDR.COM SPACESAVE.COM V32DEV.COM HELLO.COM
ECHO.COM VER.COM CLS.COM DATE.COM TIME.COM TYPE.COM MD.COM RD.COM REN.COM
FREE.COM DIR.COM COPY.COM DEL.COM SYS.COM KEYS.COM ZM.COM ASM.COM RAMDISK.COM
MEM.COM MOVE.COM HELP.COM KBD.COM FORMAT.COM FDISK.COM EDIT.COM BASIC.COM
FIND.COM SORT.COM MORE.COM CHKDSK.COM DEFRAG.COM

SETUP is complete. V32DOS boots from MEM:.
Press any key to leave SETUP.
```

The names scroll by as they are copied. Press any key.

## Restarting

SETUP leaves you at the prompt of the cartridge. To use the card as the **boot disk**, restart the console (power off and on; the emulator's Reset button does the same). This time V32DOS finds its volumes on the card and boots from `MEM:`, so the report says `Boot device: MEM:`, `CONFIG.SYS` runs and loads the byte-addressing driver, and `AUTOEXEC.BAT` runs after it. The prompt is now on the volume that holds the commands (`MEM2:\>` in this layout). The next section shows the screen.

> [!NOTE]
> **Advanced:** the cartridge must still be inserted when you restart. With the stock BIOS, only the cartridge starts V32DOS; the card holds `COMMAND.COM`, drivers and boot scripts that the kernel in the cartridge reads. With **V32BIOS**, the BIOS carries its own kernel and can boot straight from the card.

## What SETUP wrote

On the card, with the layout above:

| where | what |
|---|---|
| the partition table | two volumes: `MEM:` 16K words word-addressed, `MEM2:` the rest, byte-addressed |
| `MEM:\CONFIG.SYS`, `MEM:\AUTOEXEC.BAT` | generated for *your* layout |
| `MEM:\BYTEADDR.SYS` | the driver the first boot needs (`SPACESAVE.SYS` too, if a volume is compressed) |
| `MEM2:\DOS\*.COM` | the commands: 38 files, 494,515 bytes here |

You can read the generated files yourself. They are plain text, and they are the subject of [chapters 9 to 12](README.md#reading-order):

```text
MEM2:\>type mem:\config.sys
REM V32DOS configuration, written by SETUP.
DEVICE=BYTEADDR.SYS
DEVICE=MEM2:
MEM2:\>type mem:\autoexec.bat
PATH MEM2:\DOS;C:\DOS
ECHO Welcome to V32DOS.
ECHO Type HELP for the commands, MEM or FDISK to look around.
DATE
TIME
```

The first line loads the byte-addressing driver; the second names `MEM2:` as the volume the system runs from, which is why the prompt appears there. The `PATH` puts the commands on `MEM2:` first and the cartridge's `C:\DOS` after, so a command you copy to `MEM2:\DOS` wins over the cartridge's.

And this is the first screen of the restarted system, the **boot report**:

```text
BYTEADDR.SYS is loaded for MEM: RAM: DISK:
Boot device: MEM:

MEM:     memory card partition, 3,685 words free
         BIOS settings: none yet; v32dev mailbox: last 16384 words
         boot image: none (SYS file installs one)
MEM2:    memory card partition, 392,333 bytes free
RAM:     RAM disk, 510,368 bytes free, lost at power off
CART:    cartridge, read-only, 76 file(s)
BIOS:    not present (no V32BIOS)

Keyboard: v32kbd device on gamepad port 2
Command interpreter: C:\COMMAND.COM

PATH MEM2:\DOS;C:\DOS
ECHO Welcome to V32DOS.
Welcome to V32DOS.
ECHO Type HELP for the commands, MEM or FDISK to look around.
Type HELP for the commands, MEM or FDISK to look around.
DATE
Current date is 01-01-2026
TIME
Current time is 00:00:04
MEM2:\>
```

Read it as a map of the machine: which volumes exist and how full they are, whether a BIOS is present, where the keyboard is, which file is the shell, and then the lines of `AUTOEXEC.BAT` as they run. Notice that the RAM disk now holds 510,368 *bytes*: the byte driver was loaded for it too ("for MEM: RAM: DISK:").

## When the card is too small

A single word-addressed volume cannot hold the commands on a standard card: they need 234,568 words and a 1 MB card has 228,920 free in a volume of its own. If you ask for exactly that (type `1` volume, ENTER for the size, `W` for word addressing) SETUP does the arithmetic **before it erases anything** and stops:

```text
MEM: will hold about 229,072 words.
The commands need 234,568.
BASIC, ZM and ASM, each if it fits: +143,600 (too much) +43,436 (too much) +108,
892 (too much)

The commands do not fit on MEM:. Nothing was changed.
Run SETUP again with two volumes: a small word-addressed MEM: that boots,
and a byte-addressed MEM2: for the commands (ENTER at the number of
volumes takes that layout).

SETUP did not install anything. Press any key.
```

The cure is the layout of this chapter, which is also what `SETUP /D` (no questions at all) now does. A card larger than the standard one, or a host disk, may well hold everything in one word-addressed volume; SETUP works it out each time and tells you.

> [!NOTE]
> **Students:** the arithmetic is the whole lesson. 234,568 words is more than 228,920, so it fails; the same commands on a byte-addressed volume are 198,692 bytes, about 49,700 words of card, so they fit with room to spare. Chapter 14 goes into it.

## Running SETUP again

`SETUP` can be run from the prompt at any time, from the cartridge or from the card. Run it after changing your mind about the layout. It erases the card first, so copy off your files, as the warning says.

## Try it

1. **Everyone.** Run SETUP with the layout in this chapter. After restart, what does the banner say for `Boot device`?
2. **Newcomers.** Answer `N` at the first question, then type `SETUP`. Do you get the same question? Press ESC at each prompt until it ends.
3. **System builders.** Plan a three-volume layout: a small word-addressed `MEM:`, a byte-addressed `MEM2:` for the system, and a compressed `MEM3:` for data. Which prompts appear for each volume, and which do not?
4. **Students.** The 35 commands take about 198,700 words on a word-addressed volume and 198,692 bytes on a byte-addressed one. How many words of card is 198,692 bytes? The one-volume figure of 234,568 words is larger than 198,700: what accounts for the difference?
5. **Advanced.** Why can the first volume not be byte addressed, and why can it not be compressed? Both answers are in the text; find them.

Next: [the prompt, drives and files](04-the-prompt-drives-and-files.md).

---

← [2. Getting it running](02-getting-it-running.md) · [Index](README.md) · [4. The prompt, drives and files](04-the-prompt-drives-and-files.md) →
