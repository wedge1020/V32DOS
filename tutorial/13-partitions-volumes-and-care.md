# 13. Partitions, volumes and care

**Readers:** system builders (all of it); advanced users (the layout of the card, and what V32DOS never touches). Newcomers can skip to [Looking after a card](#looking-after-a-card).

[Chapter 3](03-first-boot-and-setup.md) had SETUP divide the memory card for you. This chapter opens the box: what the card looks like inside, what the tools `FDISK` and `FORMAT` do on their own, and the small habits that keep a card healthy. ([Chapter 5](05-working-with-many-files.md) already showed `CHKDSK` and `DEFRAG` at work; here they are part of a routine.)

## Contents

- [Words of vocabulary](#words-of-vocabulary)
- [The layout of a card](#the-layout-of-a-card)
- [FDISK](#fdisk)
- [Reading the table](#reading-the-table)
- [Partitioning by hand](#partitioning-by-hand)
- [FORMAT](#format)
- [What FORMAT refuses](#what-format-refuses)
- [Looking after a card](#looking-after-a-card)
- [What V32DOS never touches](#what-v32dos-never-touches)
- [Try it](#try-it)

## Words of vocabulary

| word | meaning here |
|---|---|
| **card** | the memory card: one file on the host, 262,144 words |
| **partition** | a slice of the card, listed in a table at its start |
| **volume** | a partition that holds files: `MEM:`, `MEM2:` ... up to `MEM8:` |
| **format** | write an empty file system into a volume (this erases it) |
| **addressing** | *word* (one character a word) or *byte* (four a word), a property of each volume; [chapter 14](14-byte-addressing-and-spacesave.md) |

Partitioning the card changes **where the volumes are**. Formatting changes **what is in one**. They are separate steps, and SETUP does both.

## The layout of a card

`FDISK` and then `T` (for table) prints the real thing. This is the card of the plain two-volume layout:

```text
Partitioned card (layout v4): 245,760 words usable + a 16384-word v32dev mailbox
  words 0..87  header, BIOS settings (64 words)
  words 88..223  boot sector (136 words used)

  #  type      volume  addressing  first word    words  of the card
  1  V32DOS    MEM:    word             4,184   16,384  6%
  2  V32DOS    MEM2:   byte            20,568  225,192  91%
  3  v32dev    -       -              245,760   16,384  (v32dev's, left alone)
```

Read it from the top of the card downwards:

1. a small **header** and the BIOS settings (words 0 to 87);
2. the **boot sector**, which holds the partition table;
3. a boot image area, when you have one (the `SYS` command can put a boot image on the card);
4. the **volumes**, one after another: here a 16K-word `MEM:` and the rest, `MEM2:`;
5. at the very end, 16,384 words that belong to the **v32dev mailbox** ([chapter 15](15-ram-disks-and-host-disks.md)). They are on the card but not part of any volume.

The percentages are shares of the card. A table entry that is out of range or overlaps another is ignored, and `T` marks it as such.

## FDISK

`FDISK` is a small menu program. Run on its own it prints the drives (the same report as at boot) and then:

```text
M,2-8,R = prepare MEM:/MEM2:..MEM8:/RAM:   P = partition   T = table
D = partition a host disk (DISK:..DISK8:)
Which (ENTER to leave FDISK)?
```

One key each, no ENTER:

| key | does |
|---|---|
| `T` | the table above |
| `P` | partitions the card: new table, **all files lost** |
| `M`, `2` to `8`, `R` | prepares (formats) that one volume: `MEM:`, `MEM2:`..`MEM8:`, or `RAM:` |
| `D` | partitions a **host disk** (chapter 15) |
| ENTER | leaves |

## Reading the table

On a card that has not been partitioned (an old or hand-made one), `T` says so:

```text
The card is not partitioned: one volume, MEM:, words 0..245759
P partitions it (a settings block, a boot area and up to eight volumes).
```

V32DOS still works with it; it is one big word-addressed volume, which is what a card was before layout v4. The cure is `P`, or SETUP.

## Partitioning by hand

`FDISK` then `P` asks, in order:

1. **Number of partitions** (0 to 8; `0` is one plain volume with no boot area).
2. **A size for each**: in words, or with `K` (1024 words); ENTER gives an equal share of what is left. At least 16K each. Two special answers: `B` for a **boot image area** and `N` for a volume of the v32nix operating system, which V32DOS leaves alone.
3. For each volume, when `BYTEADDR.SYS` is loaded, **byte-addressed (Y/N)?** ENTER means N.
4. The warning `All data on the memory card will be lost! Proceed (Y/N)?`

and then writes the table and formats every volume. A boot image and the BIOS settings are kept; everything else is gone.

For almost everyone SETUP is the better way in: it does the same and also installs the commands and writes `CONFIG.SYS` for the drivers the layout needs. `FDISK P` is for when you want a layout SETUP does not offer, or you are building a card for a project.

## FORMAT

```text
Usage: FORMAT device [/B | /W] [/S[n]]

  device  MEM: .. MEM8:   a volume of the memory card
          DISK: .. DISK8: a volume of a host disk
          RAM: .. RAM7:   a RAM disk
  /B      byte-addressed (needs BYTEADDR.SYS)
  /W      word-addressed (the default)
  /S[n]   compressed, n:1 with n from 2 to 6, default 3 (needs SPACESAVE.SYS);
          /S0 makes a plain volume; not for RAM disks
```

`FORMAT` asks before it does anything, and nothing happens on N:

```text
MEM2:\>format ram1: /b

All data on RAM1: will be lost!
Proceed with format (Y/N)? Y

Format complete (byte-addressed).
```

It keeps the addressing a volume already has unless you say `/B` or `/W`; a volume that is compressed stays compressed.

## What FORMAT refuses

All of these were tried:

```text
MEM2:\>format ram1: /s
Only a memory card or host disk volume can be compressed
MEM2:\>format mem:  /s
MEM: is the boot device and cannot be compressed
```

and the source also has `<drive> is not mounted`, `<drive> is read-only` (the cartridge and the BIOS), `SPACESAVE.SYS is not loaded for <drive>` and `BYTEADDR.SYS is not loaded for <drive>`: a driver-needing format needs its driver first (`BYTEADDR ON`, `SPACESAVE ON`).

## Looking after a card

A card is a file on your computer, and the console treats it as a disk: it can be damaged by power loss or by a bug in a program. A routine that costs little:

1. **Back it up.** The card is one `.memc` file. Copy it when the console is *not running*. A copy made while the emulator is running may be half written.
2. **Check it.** `CHKDSK MEM2:` reads the directory of a volume and reports:

   ```text
   MEM2:\>chkdsk mem2:
   Checking MEM2:  (V32DOS DISK V1, byte addressed)

     38 file(s) and 1 directory in 39 of 192 entries
     494,515 byte(s) in files, of 886,848 usable
     392,333 free in 1 gap(s), the largest 392,333: fragmentation 0%
     No problems found.
   ```

   and `CHKDSK /V MEM:` lists every file with where it starts (`\CONFIG.SYS  77  at 12504`). `CHKDSK /F` repairs what can be repaired without losing a file. [Chapter 5](05-working-with-many-files.md#is-the-card-healthy-chkdsk) has the details; a monthly run on a card that holds work is cheap insurance.
3. **Tidy it.** `DEFRAG MEM2: /Q` gathers files so the free space is one run, and says what it did: `MEM2: moved 0 file(s), 0 bytes; gaps 1 -> 1, scattered 0% -> 0%` on a volume that was already tidy. Run `CHKDSK` first, and never while a program has files open on the volume.
4. **Look at the free space** with `FREE`. With no name it reports the **current** drive; `FREE RAM:` or `FREE D:` reports that one without leaving where you are. (A card made before this was added has the old `FREE.COM` on it; copy `C:\DOS\FREE.COM` over it to get the drive name.)

   ```text
   MEM2:\>free
       392,333 bytes free on MEM2:
       of 886,848 bytes usable
       494,515 bytes in 38 file(s)
   ```

> [!NOTE]
> **Advanced:** a V32DFS volume is a table of 192 directory entries followed by the files, and each file is **one run** of units. Nothing records the free space; it is whatever no entry covers. That is why a file is never fragmented, but the free space can be, and why `CHKDSK` can check a volume from the directory alone.

## What V32DOS never touches

Three things on the card are left alone, which is useful to know when you share a card with another system or a host tool:

- the **v32dev mailbox** at the end of the card: never written by V32DOS except through the V32DEV driver, and not part of any volume;
- a **v32nix volume** (the `N` answer in `FDISK P`): no drive letter, never formatted, checked or defragmented; `T` lists it;
- the **boot sector** and the BIOS settings, except when you run `FDISK P` or `SYS`.

## Try it

1. **Everyone.** Run `FDISK`, press `T`, and then ENTER to leave. Find your `MEM:` and `MEM2:`. What share of the card does each have?
2. **System builders.** Make a RAM disk (`RAMDISK 64K`), format it with `/W` and then `/B`, and compare `FREE` on each. (Chapter 14 explains the numbers.)
3. **System builders.** Run `CHKDSK /V` on `MEM:` and say which two files it lists and why they are there.
4. **Programmers.** Write a batch file `SPACE.BAT` that shows the free space of every drive you have, one `FREE` per drive. Which drives does the boot report list?
5. **Advanced.** The card has 245,760 words of volumes plus a 16,384-word mailbox. What does the table's third row tell you about where the mailbox starts?

Next: [byte addressing and SpaceSave](14-byte-addressing-and-spacesave.md).

---

← [12. When the boot goes wrong](12-when-the-boot-goes-wrong.md) · [Index](README.md) · [14. Byte addressing and SpaceSave](14-byte-addressing-and-spacesave.md) →
