# v32dev and V32DOS: DISK: (V32DEV.SYS)

v32dev is a mailbox in the memory card through which a patched emulator and a host tool (`v32dev.py serve`) exchange
messages with the running program (v32io project, `docs/v32dev/PROTOCOL.md` version 1, `lib/v32dev/`). V32DOS uses its
block channels as **host disks**: `DISK:` ... `DISK8:` (aliases `D:` ... `D8:`): a host file that is a V32DFS volume image, or a **partitioned** image
of up to eight volumes (see Partitions). The driver is `V32DEV.SYS`. This file is what is implemented, how it behaves and what is left out.

## What v32dev is

A mailbox in the **last 16384 words of the memory card** (words 245760..262143): a 64-word header (`DEV1`), then four
**channels**, each a pair of 2024-word rings plus 16 control words. The patched emulator keeps that region in step with the
`.memc` file once a frame; the host tool answers on the other side of the file. A request and its reply take at least one
frame. Each host-side channel has a type `(class << 24) | kind`; V32DOS uses only **class 1, block** (word mode: 4 bytes
a word, 128-word sectors, `,ro` for read-only). Byte-mode channels are skipped with a message; char (serial), pipe and
socket channels are not used. **V32DOS has no serial console**: the host terminal is not needed to run it (the v32kbd
device is the keyboard), and a console would be a second input/output path in the shell for little gain.

The mailbox needs the patched emulator and a running host, and a card prepared beforehand
(`v32dev.py format game.memc --ch0 storage`; then `v32dev.py serve game.memc --ch0 storage:disk.img`).
v32sim needs neither: `v32sim -M game.memc --v32dev-host=0=storage:disk.img ...` serves channel 0 itself (the card must be a v32dev card or have
its last 64 KiB zero: it is formatted then), and its `dev detach 0`, `dev attach 0 storage:IMG`, `dev swap 0 storage:IMG`, `dev format`, `dev info`
commands change the host while the program runs. `v32mem` on a card
that is loaded in a running emulator is as unsafe as ever (the emulator does not notice outside changes; savestates
do not hold the card).

## Using it

Put `DEVICE=V32DEV.SYS` in CONFIG.SYS (the cartridge's default CONFIG.SYS has it as a comment), or run `V32DEV` at the
prompt. On the BIOS-hosted system the command is in `B:\DOS`. The driver finds the mailbox, waits for the host, reads the
channel descriptors and registers one disk per word-mode block channel: channel 0 is `DISK:`, 1 is `DISK2:`, 2 is `DISK3:`,
3 is `DISK4:` (a partitioned channel takes the first free names for its volumes). It says what it found, for example:

    V32DEV: channel 0 is DISK: (65536 words)
    V32DEV: channel 1 is partitioned: DISK2: DISK3: (131072 words)
    V32DEV: the mailbox is there, but no host serves it (v32dev.py serve CARD --ch0 storage:FILE)

Other messages: no memory card; no mailbox (stock emulator, or card not prepared); a mailbox with no patched emulator;
a byte-mode channel skipped. `V32DEV` run again rescans (a host started later, or restarted, or a swapped image:
registered disks are remounted); `V32DEV` as a stub in `B:\DOS` / the cartridge behaves the same.

`DISK:` is an ordinary volume: `DIR`, `COPY`, `TYPE`, `MD`, `DEL`, `FREE`, `FORMAT D:` (a V32DFS volume; `/B`, `/W`, `/S` as for the card), `FDISK` lists them with their size. A `,ro` image shows as read only (every write is refused). A volume
that has not been formatted reads as unformatted like a blank card. Size is whatever the host file is (not limited to the
240K words of the card). A disk is word-addressed unless you make it otherwise: with BYTEADDR.SYS on for it (`DEVICE=BYTEADDR.SYS` serves
`DISK:` too; `/DISK` alone names just the disks) `FORMAT D: /B` makes a byte-addressed volume, four characters to a word,
and the host image holds four times as much (the file is the same four host bytes to a word). It is mounted as it was
made, whichever driver starts first.

## Partitions, compression and booting

A host disk can be partitioned like the memory card, with the same boot sector (layout v4, `docs/BOOT.md`): up to eight
V32DFS volumes of chosen sizes, which appear as `DISK:`, `DISK2:` ... in table order, each word- or byte-addressed.
`FDISK` then `D` asks which disk, how many partitions (0: one plain volume again) and their sizes, whether each is
byte-addressed (when BYTEADDR serves `DISK:`) and, after a warning, writes the table and formats every volume. `T` shows
the table of each host disk. A disk is partitioned when its first words carry the V32DOS signature and a v4 header
(otherwise it is one volume over the whole image, as before). V32DOS names the volumes in the order of their
first words; `V32DEV` shows `partitioned: DISK: DISK2:`. A table that is damaged or has overlapping entries mounts
nothing from the bad entries (the same `part_mountable` rule as the card). Nothing is partitioned unless you ask.

A host disk answers a request in a frame or more, so a big compressed volume takes a while to make (FORMAT prints dots while
it clears the block map, which is written in 1024-word steps; the volume's map is read back that way at each mount).
`SPACESAVE.SYS` serves host disks too: `SPACESAVE ON`, then `FORMAT D: /S` makes a compressed volume (`/S0` plain
again), as `FORMAT MEM2: /S` does on the card. The boot device cannot be compressed.

**Booting from a partition.** The card (or cartridge) still starts V32DOS, since only it can load the driver for the
mailbox. Its `CONFIG.SYS` names the driver and then the partition to continue from:

    DEVICE=V32DEV.SYS
    BOOT=D:

`BOOT=` takes effect once the rest of that CONFIG.SYS has been read: the partition becomes the boot device and the
current drive, V32DOS runs *its* `CONFIG.SYS` (further `DEVICE=`, `PATH=`, `SHELL=`; a `BOOT=` there is ignored), then
`COMMAND.COM` and `AUTOEXEC.BAT` are taken from it. If the partition is not there (host not running) it says
`BOOT=D:: not available (is V32DEV running?)` and carries on from the card. The partition is a plain, word-addressed,
uncompressed volume (so that nothing needs a driver); it is an ordinary V32DFS volume with `CONFIG.SYS` and
`AUTOEXEC.BAT` in its root.

Failures: a registration whose mount fails leaves the device absent (so a failed read can never look blank and be
formatted over a good image). A host that stops answering mid-use gives `The disk did not answer (is the host
running?)` (`DOS_ERR_IO`, 18) after 300 frames; reads return zeros and nothing is half-written silently. The shell stays
usable, and `V32DEV` after the host is back reconnects.

## How it is built

* **Dynamic device table (API 11).** Device numbers 14..17 and 22..25 are the host disks `DISK:`..`DISK8:` (`DOS_DEVICES` is 26, `DOS_DISKS` 8, `DOS_DISK_DEV(i)` maps a slot to its device); RAM1:-RAM7: are 7..13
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
* **Partitioned disks (API 15).** One `struct dos_disk` can back several devices: each volume is a window (`dfs_base`,
  `dfs_span`) over the one disk, found from the boot sector at registration (`dsk_mount_all` in `src/fs.c`).
  `disk_remount` returns the first volume's device; `disk_volumes(device, devs)` lists the volumes of a disk;
  `disk_layout` reads its table; `disk_partition(device, count, size, mode)` writes a new one and formats the volumes
  (FDISK `D`); `disk_remove` removes all of a disk's volumes at once (it refuses while one is the current drive or is
  in use). `media_read`/`media_write` reach a volume's storage below any compression layer (SPACESAVE uses them for
  the card and for host disks alike).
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

`tests/dev.py` runs it all in v32sim, which plays both parts of the mailbox: the emulator's and (`--v32dev-host=0=storage:IMAGE`, v32sim 20261123 or later) the host's;
`python3 tests/dev.py` (no v32io needed; until 20261123 it ran the real `v32dev.py serve` as a second process, paced at 2.5 ms a frame; the host's coming and going are
the `dev detach 0` / `dev attach 0 storage:IMG` / `dev swap 0 storage:IMG` commands). `bios/tests/hostdisk.py` boots V32BIOS from a host disk the same way. -- DISK: appears, FORMAT D:, COPY both ways, a program from D:,
the host killed mid-copy (error, shell alive), the host back (mounted again at the prompt), the image swapped (blank
volume seen), `SETUP /S:D:`. Earlier, tested on a patched headless emulator against the real host tool: boot with `DEVICE=V32DEV.SYS`, `DIR`/`COPY` (a large
file)/`MD`/`FREE`/`DEL`/`FORMAT D:`/`FDISK`; no host (message, device absent); host killed during a COPY (error, shell
alive); the BIOS-hosted build with the driver in `B:\DOS`. The real host (`v32dev.py serve`, a separate process) needs the emulator to run slowly enough to answer
(`V32SHOT_FRAME_US=3000` in the headless runner); v32sim's native host does not.
