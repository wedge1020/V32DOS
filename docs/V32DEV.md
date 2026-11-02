# v32dev and V32DOS: DISK: (V32DEV.SYS)

v32dev is a mailbox in the memory card through which a patched emulator and a host tool (`v32dev.py serve`) exchange
messages with the running program (v32io project, `docs/v32dev/PROTOCOL.md` version 1, `lib/v32dev/`). V32DOS uses its
block channels as **host disks**: `DISK:` ... `DISK4:` (aliases `D:` ... `D4:`), each a host file that is a V32DFS volume
image. The driver is `V32DEV.SYS`. This file is what is implemented, how it behaves and what is left out.

## What v32dev is

A mailbox in the **last 16384 words of the memory card** (words 245760..262143): a 64-word header (`DEV1`), then four
**channels**, each a pair of 2024-word rings plus 16 control words. The patched emulator keeps that region in step with the
`.memc` file once a frame; the host tool answers on the other side of the file. A request and its reply take at least one
frame. Each host-side channel has a type `(class << 24) | kind`; V32DOS uses only **class 1, block** (word mode: 4 bytes
a word, 128-word sectors, `,ro` for read-only). Byte-mode channels are skipped with a message; char (serial), pipe and
socket channels are not used. **V32DOS has no serial console**: the host terminal is not needed to run it (the v32kbd
device is the keyboard), and a console would be a second input/output path in the shell for little gain.

The mailbox needs the patched emulator and a running host, and a card prepared beforehand
(`v32dev.py format game.memc --ch0 storage`; then `v32dev.py serve game.memc --ch0 storage:disk.img`). `v32mem` on a card
that is loaded in a running emulator is as unsafe as ever (the emulator does not notice outside changes; savestates
do not hold the card).

## Using it

Put `DEVICE=V32DEV.SYS` in CONFIG.SYS (the cartridge's default CONFIG.SYS has it as a comment), or run `V32DEV` at the
prompt. On the BIOS-hosted system the command is in `B:\DOS`. The driver finds the mailbox, waits for the host, reads the
channel descriptors and registers one disk per word-mode block channel: channel 0 is `DISK:`, 1 is `DISK2:`, 2 is `DISK3:`,
3 is `DISK4:`. It says what it found, for example:

    V32DEV: channel 0 is DISK: (65536 words)
    V32DEV: the mailbox is there, but no host serves it (v32dev.py serve CARD --ch0 storage:FILE)

Other messages: no memory card; no mailbox (stock emulator, or card not prepared); a mailbox with no patched emulator;
a byte-mode channel skipped. `V32DEV` run again rescans (a host started later, or restarted, or a swapped image:
registered disks are remounted); `V32DEV` as a stub in `B:\DOS` / the cartridge behaves the same.

`DISK:` is an ordinary volume: `DIR`, `COPY`, `TYPE`, `MD`, `DEL`, `FREE`, `FORMAT D:` (a V32DFS, word-addressed; `/B`
is refused), `FDISK` lists them with their size. A `,ro` image shows as read only (every write is refused). A volume
that has not been formatted reads as unformatted like a blank card. Size is whatever the host file is (not limited to the
240K words of the card). A disk is word-addressed unless you make it otherwise: with BYTEADDR.SYS on for it (`DEVICE=BYTEADDR.SYS` serves
`DISK:` too; `/DISK` alone names just the disks) `FORMAT D: /B` makes a byte-addressed volume, four characters to a word,
and the host image holds four times as much (the file is the same four host bytes to a word). It is mounted as it was
made, whichever driver starts first. SPACESAVE.SYS does not serve a host disk, and a disk cannot be partitioned: a host
image is one volume (use up to four channels for more).

Failures: a registration whose mount fails leaves the device absent (so a failed read can never look blank and be
formatted over a good image). A host that stops answering mid-use gives `The disk did not answer (is the host
running?)` (`DOS_ERR_IO`, 18) after 300 frames; reads return zeros and nothing is half-written silently. The shell stays
usable, and `V32DEV` after the host is back reconnects.

## How it is built

* **Dynamic device table (API 11).** Device numbers 14..17 are the host disks (`DOS_DEVICES` is 18); RAM1:-RAM7: are 7..13
  as before. A disk is a `struct dos_disk` (`name`, `words`, `readonly`, `id`, `read`, `write` callbacks with an `id`
  the driver chooses). New API members: `disk_register(d)` (returns the device number or an error; mounts it and
  allocates its directory, like a RAM disk; a failed mount leaves it absent), `disk_remove(device)`, `disk_device(d)`
  and `disk_remount(device)`. `dfs_wread`/`dfs_wwrite` have a disk branch next to the RAM and card ones; everything above them
  (V32DFS, FORMAT, COPY, DIR) is unchanged. Names and aliases are two tables (`dev_name[]`, `dev_alias[]` in `src/fs.c`).
* **The driver (`mod/v32dev.c`, V32DEV.SYS).** It stays resident (`os->driver_register`), format -1 (never a volume
  maker), no libc. It speaks PROTOCOL.md directly: a message is `[N][opcode][N words]`; storage READ (1)
  `tag, sector, count` replies 129 `tag, status, data`; WRITE (2) replies 130; FLUSH (3) replies 131. A partial sector write is
  read-modify-write; FLUSH follows each write call. Liveness comes from the emulator heartbeat (header word 9) and the
  host heartbeat (control word 2); the driver probes once a frame while it waits (`kbd_poll`, `end_frame`), so the
  keyboard keeps working during a slow transfer. About 15 sectors a frame at best: COPY of a 30K-word file takes about a second.
* **Not required.** V32DOS works as before with no mailbox, a stock emulator or no host: with no `DEVICE=V32DEV.SYS` nothing
  is probed (boot is as fast as ever), and `D:` just says it is not mounted. V32BIOS is not needed either; when it is
  present the driver is in `B:\DOS`.
* **Partition table.** The type-2 (V32DEV) entry is still only a marker for tools; V32DOS finds the mailbox by position and
  magic. Type 1 entries mount only if in range and overlapping neither a type-2 entry nor an earlier volume
  (`mod/partok.h`). No new type is needed: a host disk is a device, not a region of the card.

## Hot swap, and installing from DISK:

A running disk follows the host. The channel's **host session** word changes whenever the host starts serving it (a new
image, a restart) and the channel also drops out and back in when the host's heartbeat stops for two seconds. The driver
notes either, and **before each prompt** (`struct dos_driver.poll`, API 12) V32DOS asks it: the disk is mounted again
-- `disk_remount` for an image of the same size, a new `DISKn:` registration for another size, which needs the old one
not to be busy (it is tried again at the next prompt) -- and it prints `V32DEV: channel 0 is DISK:`. Nothing is
polled while a command runs, and files open on the disk are not tracked: close them before swapping. `V32DEV` by hand does the same
at any time.

`SETUP /S:D:` installs V32DOS from the install set found on that device (`\DOS\*.COM`, and `COMMAND.COM`,
`BYTEADDR.SYS`, `SPACESAVE.SYS` in its root). The shell can also use a host disk as its command source without
installing: `PATH D:\DOS;C:\DOS` and `SHELL=D:\COMMAND.COM` in `CONFIG.SYS` (after `DEVICE=V32DEV.SYS`).

## Not done, and why

* **Byte-mode channels** (`,bytes`): a byte-mode file holds one byte per word, for plain files (text, a FAT image).
  V32DOS has no file system for them, and a V32DFS volume does not fit eight bits a word, so they stay refused with a
  message. (A V32DFS image served in word mode is already four bytes a word on the host.)
* **Serial, pipe and socket classes**: V32DOS has no use for them; there is no serial console by design (the v32kbd
  keyboard is the console). `V32DEV` names the channel and leaves it alone.
* The card's volumes are **eight** now (`DOS_VOLUMES`, MEM:..MEM8:; the partition table has room for 16 entries, the
  rest of them are ignored with a note in FDISK's `T`).

## Testing notes

`tests/dev.py` runs it all in v32sim (which plays the emulator's part of the mailbox) against the real `v32dev.py serve`:
`V32DEV_PY=.../v32io/tools/v32dev.py python3 tests/dev.py` -- DISK: appears, FORMAT D:, COPY both ways, a program from D:,
the host killed mid-copy (error, shell alive), the host back (mounted again at the prompt), the image swapped (blank
volume seen), `SETUP /S:D:`. Earlier, tested on a patched headless emulator against the real host tool: boot with `DEVICE=V32DEV.SYS`, `DIR`/`COPY` (a large
file)/`MD`/`FREE`/`DEL`/`FORMAT D:`/`FDISK`; no host (message, device absent); host killed during a COPY (error, shell
alive); the BIOS-hosted build with the driver in `B:\DOS`. The host needs the emulator to run slowly enough to answer
(`V32SHOT_FRAME_US=3000` in the headless runner).
