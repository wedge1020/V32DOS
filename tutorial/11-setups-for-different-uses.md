# 11. Setups for different uses

**Readers:** system builders (all of it); everyone else, find your row in [the table](#which-setup-is-for-whom) and read that section only.

Chapters 9 and 10 explained the two files. This chapter puts them together into **complete setups**, each one a card layout from [SETUP](03-first-boot-and-setup.md) plus the `CONFIG.SYS` and `AUTOEXEC.BAT` that go with it. Every one of them was built and booted for this tutorial.

## Contents

- [Which setup is for whom](#which-setup-is-for-whom)
- [A. The plain two-volume card](#a-the-plain-two-volume-card)
- [B. Three volumes, with compression](#b-three-volumes-with-compression)
- [C. A fast scratch drive](#c-a-fast-scratch-drive)
- [D. A cartridge-only system](#d-a-cartridge-only-system)
- [E. A host disk for development](#e-a-host-disk-for-development)
- [Changing your mind later](#changing-your-mind-later)
- [Try it](#try-it)

## Which setup is for whom

| you are | start with |
|---|---|
| a newcomer | **A**, the defaults. Press ENTER at the first SETUP question |
| keeping lots of text and little else | **B**: compression holds about four times as much |
| working with big temporary files, or pipes | **C**: add a RAM disk |
| just trying it, or testing a program | **D**: no card at all |
| a programmer with an editor on the computer | **E**: files live on the computer, not in the card |

All of them share the one fact of the console: the memory card is **small** (241,576 words after the reserved part), shared by every volume, and it is the only place that survives power off.

## A. The plain two-volume card

What SETUP gives you when you press ENTER:

| volume | size | addressing | holds |
|---|---|---|---|
| `MEM:` | 16K words | word | `CONFIG.SYS`, `AUTOEXEC.BAT`, `COMMAND.COM`, the drivers; it boots |
| `MEM2:` | the rest of the card | byte | the commands, your files |

```text
REM V32DOS configuration, written by SETUP.
DEVICE=BYTEADDR.SYS
DEVICE=MEM2:
```

```text
PATH MEM2:\DOS;C:\DOS
ECHO Welcome to V32DOS.
...
```

Your files go on `MEM2:`. Nothing to configure; it is the setup that the other four are variations of.

## B. Three volumes, with compression

For a card of mostly text, source code and notes. SETUP asked for three volumes: `MEM:` 16K words (word-addressed), `MEM2:` 120K words (byte-addressed, the commands), and `MEM3:` byte-addressed **and compressed 4:1**.

```text
REM V32DOS configuration, written by SETUP.
DEVICE=BYTEADDR.SYS
DEVICE=SPACESAVE.SYS
DEVICE=MEM2:
```

The boot report:

```text
MEM:     memory card partition, 3,664 words free
MEM2:    memory card partition, 91,977 bytes free
MEM3:    memory card partition (compressed), 1,596,832 bytes free
RAM:     RAM disk, 510,368 bytes free, lost at power off
```

`MEM3:` says it can hold **1,596,832 bytes**, far more than the card's raw size, because it is compressed. Use it like any other drive:

```text
MEM3:\>echo hello from a compressed volume > note.txt
MEM3:\>dir
 Volume in MEM3: is V32DOS DISK V1
 Directory of MEM3:\
NOTE.TXT                   31 bytes
     1 file(s) 31 bytes
     1,596,801 bytes free
```

and `SPACESAVE` reports how the compression is going:

```text
MEM3:\>spacesave
SPACESAVE.SYS is loaded for the memory card.
  MEM3: 102,312 holds 402,688 (4:1), 0% full, now 10.6:1
```

(The numbers mean: 102,312 words of card hold what would be 402,688 words uncompressed; the volume is promised at a ratio of 4:1 and the data in it is, for now, compressing 10.6:1.) The promise is the catch: if the data is **not** compressible, say a program or a picture, the volume fills up sooner than `free` suggests. Text is the case it is for.

> [!NOTE]
> **Advanced:** the first volume cannot be compressed (it has to be readable before any driver loads), which is why SETUP only offers compression for the volumes after it. The three-volume layout leaves the assembler out of `MEM2:` when it does not fit: the last screen says `ASM (assembler) needs 108,895 and does not fit; it is left out.` It is still on the cartridge.

## C. A fast scratch drive

`RAM:` exists in every setup. A scratch drive is one **more** RAM disk, sized for a job, kept off the card entirely:

```text
RAMDISK=RAM1,128K
```

in `CONFIG.SYS` and

```text
set temp=r:\
```

in `AUTOEXEC.BAT` so pipes use it. Build, copy and sort there, and `COPY` the results to the card at the end. A RAM disk is lost at power off: that is the point (nothing wears) and the danger (do not leave the only copy there). Chapter 15 measures it.

## D. A cartridge-only system

With no prepared memory card, or with `MEM:` unformatted, V32DOS runs from the cartridge: `C:` is the boot device and the default drive, `CONFIG.SYS` and `AUTOEXEC.BAT` are the cartridge's own, and the only drive you can write to is `RAM:`.

```text
C:\CONFIG.SYS     (model file, read only)
C:\AUTOEXEC.BAT   (offers SETUP; does DATE and TIME)
```

It is a complete system for trying a command, running a program from the cartridge, or testing something, and it is exactly what a reader sees on first launch. Nothing you do persists, so anything worth keeping goes to `RAM:` and is gone at power off.

## E. A host disk for development

With the patched emulator and `v32dev.py serve`, a file on your computer shows up as `DISK:` ([`docs/V32DEV.md`](../docs/V32DEV.md)). The `CONFIG.SYS`:

```text
DEVICE=BYTEADDR.SYS
DEVICE=V32DEV.SYS
BOOT=D:
```

makes `D:` the boot volume: its `CONFIG.SYS` and `AUTOEXEC.BAT` are used from then on, and your editor on the computer can open the image's files, or `v32dev.py` can copy them. The card itself then holds only the small boot volume. See chapter 15; this one is for the programmer who wants to work in the editor they already use.

## Changing your mind later

You do **not** have to start over to change a setup:

- **Edit the two files.** `CONFIG.SYS` and `AUTOEXEC.BAT` are only text.
- **`FORMAT`** one volume with other options, or `FDISK` to see them all, chapter 13.
- **`SETUP /R`** reinstalls the commands and rewrites `CONFIG.SYS` without touching your files; chapter 12 uses it to repair a boot.
- **Run SETUP again** for a new layout. That erases the card, so copy what matters to `RAM:` or a host disk first, then copy it back. (There is no "resize": a layout is made once.)

## Try it

1. **Newcomers.** Which setup is yours? Say why the other four are not.
2. **System builders.** Build setup C from setup A, and check the boot report.
3. **System builders.** Fill `MEM3:` of setup B with a text file copied many times. When does `free` stop matching what you copied?
4. **Programmers.** In E, the boot volume is on the host. What does the card hold, and why does `CONFIG.SYS` have to be on the card first?
5. **Students.** Compare A and B in a table of cost (what they give up) and benefit.

Next: [when the boot goes wrong](12-when-the-boot-goes-wrong.md).

---

← [10. AUTOEXEC.BAT and the PATH](10-autoexec-bat-and-the-path.md) · [Index](README.md) · [12. When the boot goes wrong](12-when-the-boot-goes-wrong.md) →
