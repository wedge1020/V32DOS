# 14. Byte addressing and SpaceSave

**Readers:** system builders (all of it); advanced users (the costs and the rules). Newcomers: read [The problem](#the-problem) and [Which volume for what](#which-volume-for-what), which is all SETUP's questions need.

A Vircon32 memory card is small: 262,144 words. Two drivers make it hold more. **`BYTEADDR.SYS`** packs four characters into each word. **`SPACESAVE.SYS`** compresses a whole volume. Chapter 3's SETUP chose them for you; this chapter shows what each one buys, what each one costs, and how to choose per volume.

## Contents

- [The problem](#the-problem)
- [Byte addressing](#byte-addressing)
- [Word against byte: the numbers](#word-against-byte-the-numbers)
- [SpaceSave](#spacesave)
- [What SpaceSave costs](#what-spacesave-costs)
- [Which volume for what](#which-volume-for-what)
- [Drivers, locks and portability](#drivers-locks-and-portability)
- [Try it](#try-it)

## The problem

The console's memory is made of 32-bit **words**. The simplest file system keeps one character in each word, which wastes three bytes in every four. That is what V32DOS did first, and it is still what a **word-addressed** volume does. It is simple, it is readable by a V32DOS with no drivers, and a text file of 100 characters takes 100 words.

## Byte addressing

A **byte-addressed** volume keeps four characters in each word and counts its sizes in **bytes**. Nothing above the storage layer knows: `COPY`, `EDIT`, `BASIC` and everything else behave as before. Only the units change:

```text
MEM2:\>free
    392,333 bytes free on MEM2:
```

where a word volume says `words`.

Which volumes are which is a property of **each volume** (stored in its own header), so one card can mix them, as the two-volume layout does: a word-addressed `MEM:` that can be read with no driver, beside a byte-addressed `MEM2:`. The command `BYTEADDR` shows the state:

```text
MEM2:\>byteaddr
BYTEADDR.SYS is loaded for MEM: RAM: DISK:
  MEM: word-addressed
  RAM: byte-addressed
  MEM2: byte-addressed
  MEM3: byte-addressed
```

You choose the addressing when you make a volume: in SETUP, with `FORMAT /B` or `/W`, or in `FDISK P` ([chapter 13](13-partitions-volumes-and-care.md)). The driver line `DEVICE=BYTEADDR.SYS` (chapter 9) is what lets V32DOS *read* a byte-addressed volume; it has `/MEM`, `/RAM` and `/DISK` switches to serve only the card, only RAM disks, or only host disks.

## Word against byte: the numbers

The same 64K-word RAM disk, formatted both ways (all captured):

```text
RAM1:\>free                              (after FORMAT RAM1: /W)
    53,032 words free on RAM1:
    of 53,032 words usable
    0 words in 0 file(s)

RAM1:\>free                              (after FORMAT RAM1: /B)
    248,224 bytes free on RAM1:
    of 248,224 bytes usable
    0 bytes in 0 file(s)
```

Two effects, and they are different:

- **Characters per word:** the byte volume's 248,224 bytes are 62,056 words' worth, so it also uses the words better;
- **Directory overhead:** a volume has 192 directory entries. A word volume spends **65 words** on each (12,480 words, nearly a fifth of this RAM disk); a byte volume spends **18** (3,456). A name no longer needs a word for every letter.

So a byte volume holds 248,224 characters, against 53,032 for the word one: **4.7 times**, from a slice of memory of the same size. On the whole card, the usual figure is "about 1 MB of files instead of 250 KB".

Where it matters less: a volume of 100 tiny files is mostly directory in both, and a *program's* data in a byte volume is the same bytes it would have been.

## SpaceSave

`SPACESAVE.SYS` compresses a **whole volume**. The volume is a partition of the card whose header says it is compressed; inside it is an ordinary V32DOS volume several times bigger than the partition. You make one with:

```text
FORMAT MEM3: /S              compressed 3:1
FORMAT MEM3: /S4 /B          4:1, byte-addressed inside
FORMAT MEM3: /S0             back to a plain volume
```

`/Sn` is the ratio the volume is **made for**, 2 to 6: its logical size is n times what the partition can really hold *if* the data compresses n:1. The chapter 11 card had one at 4:1:

```text
MEM3:\>free
    1,596,832 bytes free on MEM3:
    of 1,596,832 bytes usable
    0 bytes in 0 file(s)
```

1.6 million bytes of room, in a slice of the card of about 100,000 words. Then we put the system's commands in it, 37 files, 385,623 bytes:

```text
MEM3:\>copy mem2:\dos\*.com mem3:\
37 file(s) copied
MEM3:\>free
    520,704 bytes free on MEM3:
    of 1,596,832 bytes usable
    385,623 bytes in 37 file(s)
    (compressed: free is estimated at the ratio the files get so far)
MEM3:\>spacesave
SPACESAVE.SYS is loaded for the memory card.
  MEM3: 102,312 holds 402,688 (4:1), 42% full, now 2.2:1
```

Read the last line as: 102,312 words of card hold a volume of 402,688 words (made for 4:1); it is 42% full; the files so far compress at **2.2:1**, not the 4:1 the volume was made for. So `free` stopped saying 1.6 million: it *estimates* what is left **at the ratio the files get**. Program files are a hard case; text does better (the documentation says 4:1 to 8:1 on a word volume).

## What SpaceSave costs

A compressed volume trades room for a few things:

- **The estimate moves.** `free` is a forecast. Data that compresses worse than the volume was made for fills it early; a file that does not fit is refused when it is closed (`Disk full`), and nothing of it is recorded.
- **Time.** Blocks are compressed and decompressed as files are written and read. A small cache keeps four blocks; a block is compressed when it leaves the cache, when a file is closed and before every prompt.
- **Deleting does not return the room at once.** A deleted file's data stays on the card, compressed, until its units are written again. `DEFRAG` clears the free space (zeros take no room) and then `SPACESAVE` shows the ratio rise: `DEFRAG MEM3: /Q` printed `0 bytes of old data cleared from the free space (it took room on the card)` on the volume above, which had nothing deleted.
- **A power cut** while a block is being rewritten can damage that one block. Back up what matters (chapter 13).
- **It cannot be the boot volume.** `CONFIG.SYS` is read before any driver loads, so the boot volume stays plain; `FORMAT MEM: /S` says `MEM: is the boot device and cannot be compressed`.
- **It is for card and host-disk volumes only**, not RAM disks.

A byte-addressed volume has already packed its characters, so compression gains less on it, about 1.5:1 to 2:1 on top of its 4:1. A word-addressed volume compresses more, since three words in four are empty padding. Text, source and notes are the cases it is for.

## Which volume for what

| the volume holds | make it | because |
|---|---|---|
| `CONFIG.SYS`, `AUTOEXEC.BAT`, `COMMAND.COM`, the drivers (the boot volume) | word, plain, 16K | readable with no driver; cannot be compressed |
| the system's commands, your work | **byte**, plain | four times the room, no estimate, no time cost |
| a lot of text, source, notes you rarely change | byte, **compressed** | most room; the cost is the estimate |
| large files that do not compress (programs, saved data) | byte, plain | compression gains little and fills early |
| something another V32DOS must read with no driver | word | it reads there with no `BYTEADDR.SYS` |
| scratch | RAM disk ([chapter 15](15-ram-disks-and-host-disks.md)) | nothing wears, nothing is kept |

If you cannot decide, take SETUP's defaults (chapter 3): they are the first two rows.

## Drivers, locks and portability

A volume that needs a driver which has not loaded is **locked** (chapter 12): not broken, not readable until the driver is on. The two drivers are independent: a compressed volume says `compressed volume (needs SPACESAVE.SYS)`, a byte volume `byte-addressed card (needs BYTEADDR.SYS)`. `BYTEADDR ON` and `SPACESAVE ON` load them from the prompt for the session.

For files on and off the card, the **host** has a tool, `v32mem`, that lists, inserts and extracts files from a card. It understands byte volumes and compressed ones (it unpacks one when it opens it and packs it again when it saves). Later chapters come back to building cards on the host.

> [!NOTE]
> **Advanced:** the cost of byte addressing is the one in the table of the doc: a directory entry is 18 words instead of 65, and `start` and `size` count bytes at any alignment, so a file can start in the middle of a word. A V32DOS with no driver sees such a volume as locked, never as garbage; the header version word says which kind a volume is (1 word, 2 byte; 5 is compressed).

## Try it

1. **Everyone.** Run `BYTEADDR` and say which of your volumes is word-addressed and why that one.
2. **System builders.** Reproduce the numbers above: make a RAM disk, format it `/W`, run `FREE` on it, format it `/B`, and run `FREE` again. Which grows more, the size or the directory share?
3. **System builders.** On a card with a compressed volume, copy text files into it until `SPACESAVE` shows the ratio settling. What ratio do *your* files get?
4. **Students.** Explain why a compressed volume's free space is an *estimate* and a plain one's is not.
5. **Advanced.** Why can the boot volume be byte-addressed in the host-disk setup of chapter 15 (which worked) while the documentation says to keep it plain and word-addressed?

Next: [RAM disks and host disks](15-ram-disks-and-host-disks.md).

---

← [13. Partitions, volumes and care](13-partitions-volumes-and-care.md) · [Index](README.md) · [15. RAM disks and host disks](15-ram-disks-and-host-disks.md) →
