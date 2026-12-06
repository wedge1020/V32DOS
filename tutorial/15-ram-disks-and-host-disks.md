# 15. RAM disks and host disks

**Readers:** system builders (all of it); programmers and advanced users, who will use [host disks](#host-disks) most. Newcomers can stop after [RAM disks](#ram-disks).

Two kinds of drive are not part of the memory card. A **RAM disk** lives in the console's memory: fast, plentiful, and gone at power off. A **host disk** is a file on the computer the emulator runs on, shown to V32DOS as a drive: big, shared with the computer, and kept. Between them they cover what the card cannot.

## Contents

- [RAM disks](#ram-disks)
- [Making and removing RAM disks](#making-and-removing-ram-disks)
- [Using a RAM disk](#using-a-ram-disk)
- [Host disks](#host-disks)
- [Making a host disk appear](#making-a-host-disk-appear)
- [Using DISK:](#using-disk)
- [Booting from a host disk](#booting-from-a-host-disk)
- [When the host goes away](#when-the-host-goes-away)
- [Try it](#try-it)

## RAM disks

`RAM:` exists in every setup, made at boot (128K words by default). There can be up to eight: `RAM:` and `RAM1:` to `RAM7:`. A RAM disk is made of the **heap**, the memory every program shares, so a big one leaves less for programs (`MEM` shows both). It is emptied at power off, which is the point: nothing wears, and nothing is kept.

## Making and removing RAM disks

The command is `RAMDISK`:

```text
RAMDISK                 list the RAM disks and their sizes
RAMDISK 64K             make a new one in the first free name (RAM1: ...)
RAMDISK 64K RAM3        make RAM3: (or make it again: it comes out empty)
RAMDISK /D RAM3         take it away and give the memory back
```

A size is in words, or digits with `K` or `M`: 16K to 1M words. As typed:

```text
MEM2:\>ramdisk
  RAM: 131,072 words
MEM2:\>ramdisk 64K
RAM1: made
MEM2:\>ramdisk
  RAM: 131,072 words
  RAM1: 65,536 words
MEM2:\>ramdisk /d ram1
RAM1: removed
```

`RAM:` can be made again at another size but not removed. A disk with a file open, or the current drive, cannot be touched. The same sizes can be set at every boot in `CONFIG.SYS`: `RAMDISK=256K` for `RAM:`, `RAMDISK=RAM2,64K` for another ([chapter 9](09-config-sys.md#ramdisk)).

A new RAM disk comes out empty. To choose its addressing, format it:

```text
MEM2:\>format ram1: /b
All data on RAM1: will be lost!
Proceed with format (Y/N)? Y
Format complete (byte-addressed).
```

(While `BYTEADDR.SYS` is on for RAM disks, one made at boot is byte-addressed already. `FORMAT /W` makes it word-addressed again. See [chapter 14](14-byte-addressing-and-spacesave.md) for what that changes: 64K words are 248,224 bytes as bytes and 53,032 words as words.)

## Using a RAM disk

It is a drive like any other:

```text
MEM2:\>copy mem2:\dos\edit.com ram1:\
    12428 byte(s) copied
MEM2:\>dir ram1:

 Volume in RAM1: is V32DOS RAM DISK
 Directory of RAM1:\

.                   <DIR>
..                  <DIR>
EDIT.COM               12,428 bytes

     1 file(s) 12,428 bytes
     2 dir(s)
     235,796 bytes free
```

What it is for:

- **Pipes.** `SET TEMP=R:\` sends pipe files here and off the card ([chapter 6](06-redirection-pipes-and-filters.md#temp-keeping-pipes-off-the-card)).
- **Builds.** Assemble or compile into `RAM:`, then copy the result to the card ([chapter 11](11-setups-for-different-uses.md#c-a-fast-scratch-drive)).
- **Experiments.** Anything you might wreck: it is gone at the next start.

The danger is the same fact: **do not leave the only copy of anything on a RAM disk**.

## Host disks

A **host disk** is a file on the computer that runs the console. V32DOS sees it as `DISK:` (also `D:`), and up to eight as `DISK:` to `DISK8:`. It is an ordinary V32DOS volume: `DIR`, `COPY`, `TYPE`, `MD`, `DEL`, `FREE`, `FORMAT`, `FDISK`, everything. What is different:

- **Its size is whatever the host file is**, not limited to the card's 240K words;
- **The computer can see it**, so your own editor, version control and scripts can work on the same files;
- it **needs the mailbox** in the card and a host to answer: the driver `V32DEV.SYS`, and either a patched emulator with the host tool `v32dev.py serve`, or `v32sim`.

The mailbox is the 16,384 words at the very end of the card ([chapter 13](13-partitions-volumes-and-care.md#the-layout-of-a-card)). V32DOS and the host talk through it: a request and its reply take at least one frame, so a host disk is slower than the card. Reading and writing 30K words takes about a second.

## Making a host disk appear

On the computer, prepare the card once and serve an image (see the v32dev documents, `docs/V32DEV.md`, for the real emulator):

```text
v32dev.py format game.memc --ch0 storage
v32dev.py serve  game.memc --ch0 storage:disk.img
```

and in V32DOS load the driver, either by hand or with `DEVICE=V32DEV.SYS` in `CONFIG.SYS`:

```text
MEM2:\>v32dev
V32DEV: channel 0 is DISK: (65536 words)
```

The image here was a fresh file of 262,144 bytes (65,536 words of four bytes). A new, empty one has no volume yet, and V32DOS will not guess:

```text
MEM2:\>dir d:
Card in DISK: is blank (use FDISK to prepare it)
```

That message is the safety: an image that cannot be read never looks blank, so a failed read can never be formatted over a good volume. If the host is not running, V32DEV says so (`the mailbox is there, but no host serves it`) and `D:` stays unmounted.

## Using DISK:

```text
MEM2:\>format d: /b
All data on DISK: will be lost!
Proceed with format (Y/N)? Y
Format complete (byte-addressed).
MEM2:\>copy mem2:\dos\edit.com d:\
    12428 byte(s) copied
MEM2:\>md d:\src
MEM2:\>echo hello from the host disk > d:\src\hello.txt
MEM2:\>d:
DISK:\>dir

 Volume in DISK: is V32DOS HOST DISK
 Directory of DISK:\

.                   <DIR>
..                  <DIR>
SRC                 <DIR>
EDIT.COM               12,428 bytes

     1 file(s) 12,428 bytes
     3 dir(s)
     235,771 bytes free
DISK:\>free
    235,771 bytes free on DISK:
    of 248,224 bytes usable
    12,453 bytes in 2 file(s)
```

`FORMAT D: /B` needs `BYTEADDR.SYS` to be serving disks (it serves `DISK:` by default: `/DISK` alone names just the disks). `FORMAT D: /S` makes a compressed volume, as on the card.

A disk can also be **partitioned** like the card: `FDISK`, then `D`, asks which disk, how many partitions and their sizes, and makes `DISK:`, `DISK2:` ... in table order. `T` shows the table of each host disk.

## Booting from a host disk

The card (or the cartridge) still starts V32DOS, because only it can load the driver for the mailbox. Its `CONFIG.SYS` then names the driver and the drive to continue from:

```text
MEM2:\>type mem:\config.sys
REM V32DOS configuration, written by SETUP.
DEVICE=BYTEADDR.SYS
DEVICE=MEM2:
DEVICE=V32DEV.SYS
BOOT=D:
```

`D:` had its own `CONFIG.SYS` (a comment) and an `AUTOEXEC.BAT` of one `ECHO`. After a restart:

```text
V32DOS Version 20261206-dev
A DOS for the Vircon32 fantasy console
V32DEV: channel 0 is DISK: (65536 words)
BYTEADDR.SYS is loaded for MEM: RAM: DISK:
V32DEV.SYS is loaded: 1 disk(s)
Booting from DISK:
Boot device: DISK:

MEM:     memory card partition, 3,659 words free
MEM2:    memory card partition, 392,333 bytes free
RAM:     RAM disk, 510,368 bytes free, lost at power off
DISK:    v32dev channel 0, 235,702 bytes free
CART:    cartridge, read-only, 76 file(s)
BIOS:    not present (no V32BIOS)

Keyboard: v32kbd device on gamepad port 2
Command interpreter: C:\COMMAND.COM

echo This is D:\AUTOEXEC.BAT running.
This is D:\AUTOEXEC.BAT running.
DISK:\>
```

`Booting from DISK:` is the new line. From there `CONFIG.SYS` and `AUTOEXEC.BAT` are read from `DISK:`, and the prompt is on it. Four rules:

- `BOOT=` takes effect after the rest of the first `CONFIG.SYS`, so `DEVICE=V32DEV.SYS` has to come before it;
- a `BOOT=` in the second `CONFIG.SYS` is ignored (no chains);
- if the host is not running, you get `BOOT=D:: not available (is V32DEV running?)` and the boot **carries on from the card**;
- the documentation recommends the boot partition be a plain, word-addressed, uncompressed volume, so nothing has to be loaded to read it. Here `BYTEADDR.SYS` loaded before the `BOOT=` took effect, and a byte-addressed `D:` worked. That is the order of the file; a word volume is safer if you rearrange it.

Your **commands** need not be copied to the host disk at all: `PATH D:\DOS;C:\DOS` and `SHELL=D:\COMMAND.COM` in the `CONFIG.SYS`, after the `DEVICE=V32DEV.SYS` line, use it as a command source. `SETUP /S:D:` installs V32DOS **from** an install set found on a host disk.

## When the host goes away

A disk that was working follows the host. The channel carries a session number that changes whenever the host starts serving, and a heartbeat. **Before each prompt** V32DOS asks the driver whether anything changed; if you swapped the image, it mounts the new one and prints `V32DEV: channel 0 is DISK:`. If the host stops answering in the middle of use, a command fails with `The disk did not answer (is the host running?)` after about 300 frames, reads return zeros, and nothing is half-written without saying so. `V32DEV` at the prompt reconnects once the host is back.

Two cautions:

- **Close your files before swapping an image.** Nothing tracks the files that are open on a disk.
- **Do not run the `v32mem` tool on a card a running emulator holds**: the emulator does not notice outside changes. (The same is true of a host disk image that you edit from outside while V32DOS has it mounted.)

> [!NOTE]
> **Programmers:** with `v32sim` the host is built in: `--v32dev-host=0=storage:IMAGE`, and run-time commands `dev detach 0`, `dev attach 0 storage:IMG` and `dev swap 0 storage:IMG` change the host while the program runs. That is how every screen in this chapter was captured.

## Try it

1. **Everyone.** Make a RAM disk of 64K, format it, copy a file there, and read it back. Remove the disk. Where did the file go?
2. **System builders.** Put `RAMDISK=RAM2,64K` in `CONFIG.SYS`, restart, and find `RAM2:` in the boot report. Then `FORMAT RAM2: /B` and compare `FREE` before and after.
3. **Programmers.** With `v32sim` and an empty image, bring up `DISK:`, format it, make a directory and a file, and look at the file from outside, on the host. Why must V32DOS not be running while you read the image?
4. **Advanced.** Build the host-disk boot of this chapter. Then change `BOOT=D:` so the host is not running. What does the boot report say, and which drive do you land on?
5. **Advanced.** Which of RAM disk, card volume and host disk survive power off? Which survive the emulator being closed? Which can you open in an editor on your computer?

Part IV ends here. Part V turns to programming: [BASIC](16-basic-a-first-program.md).

---

← [14. Byte addressing and SpaceSave](14-byte-addressing-and-spacesave.md) · [Index](README.md) · [16. BASIC: a first program](16-basic-a-first-program.md) →
