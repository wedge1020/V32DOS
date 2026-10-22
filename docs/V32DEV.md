# v32dev and V32DOS

What v32dev is, how V32DOS treats the card today, and what a V32DOS that *uses* v32dev would look like. Read from the
v32io project's `docs/v32dev/PROTOCOL.md` (version 1) and `lib/v32dev/`. Nothing here is implemented but the first
section; the rest is the exploration that was asked for, with the decisions it needs.

## What v32dev is

A mailbox in the **last 16384 words of the memory card** (words 245760..262143): a 64-word header (`DEV1`), then four
**channels**, each a pair of 2024-word rings plus 16 control words. A patched emulator keeps that region in step with the
`.memc` file once a frame; the host tool `v32dev.py serve` answers on the other side of the file. The program just reads
and writes card memory (`memcard.h`). A request and its reply take at least one frame.

The host announces what is at each channel's end as a type word `(class << 24) | kind`:

| class | | driver | needs |
|---|---|---|---|
| 1 block | sectors of a host file (word mode: 4 bytes a word, 128-word sectors; byte mode: a byte a word, 512-word sectors; `,ro`) | `storage.h` | READ/WRITE/FLUSH messages, about 460 KB/s in word mode |
| 2 char | a stream of words; `serial:stdio` is the terminal that runs the host | `serial.h` | `serial_read/write` |
| 3 pipe | reserved | | |
| 4 socket | tcp, udp, netplay: designed, not implemented | | |

The channel assignment is made when the card is formatted/served (`v32dev.py format game.memc --ch0 storage --ch1 serial`).

## How V32DOS fits today (patch 19)

The layout matches by construction: V32DOS's `CARD_V32DEV` (16384) is v32dev's region, and `CARD_USABLE` (245760) is where
the header starts. FDISK and `v32mem partition` record it as a **type-2 partition-table entry**, and V32DOS never
writes there, partitioned or not. Patch 19 tightened one thing: an entry of type 1 is mounted only if it is in range,
overlaps no type-2 entry (wherever v32dev's partition is) and overlaps no earlier volume (`mod/partok.h`, shared by the
kernel and `FDISK T`). The type-2 entry is only a marker for tools: v32dev itself does not read the partition table; it
finds its mailbox by position and magic. So V32DOS needs no knowledge of v32dev to coexist with it, and
`v32dev.py format` refuses to touch the area unless it is empty or already a mailbox, which is the case on a V32DOS card.

Two caveats from PROTOCOL.md that matter here: the emulator writes only modified 256-word pages, and a change made to the
card file from outside while the emulator runs is **not** picked up (so `v32mem` on a card that is loaded is as unsafe
as before); and savestates do not include the card.

## Where v32dev would be used by V32DOS

**1. A host file as a volume ("H:", the best fit).** A block channel in *word mode* is a file of 32-bit words, which is
exactly what a V32DFS volume image is. The host's `disk.img` can be any size (the card is capped at 240K words), can be
made and inspected with `v32mem` (built with a larger `CARD_WORDS` it takes images of any size, which is how the BIOS's ROM volume is made), and a byte-addressed
or compressed volume works on it unchanged, because BYTEADDR.SYS and SPACESAVE.SYS only see `dfs_wread`/`dfs_wwrite`
on words. This is the same hook the card already has: the device read/write layer in `src/fs.c` (`dfs_wread`,
`dfs_wwrite`, `dfs_total`) with another backing store, plus a device number, a name (`H:`, `HOST:`) and a directory.
Costs and things to decide:
- A new driver module `V32DEV.SYS` (`DEVICE=V32DEV.SYS`, like BYTEADDR.SYS) that registers the device, using `storage.h`
  as it is: it includes only `memcard.h`, `misc.h`, `time.h` (all SDK headers a module may use); `malloc` maps to
  `os->malloc`. It needs the API to let a driver provide a *backing store*: members to register a word device (read,
  write, size) and `end_frame`-friendly blocking. `storage_read` blocks by ending frames, so a file read takes frames
  (at best 15 sectors of 128 words per frame): COPY of a 30K-word file is about a second. The V32DOS pump
  (`set_pump`) already exists for keeping the keyboard and music alive during waits.
- Device table: devices are numbered statically (`DOS_DEVICES`, `dfs_dir_fixed[]`); one more word device is a small
  change; a dynamic table is the larger one (already wanted for more than four volumes).
- A card with no mailbox, a stock emulator or no host gives `NOEMU`/`NOHOST`: the device simply stays absent, like an
  unconnected card. The driver would probe at mount and on `FDISK`'s remount.
- Writes: `FLUSH` after a directory write; the host may be killed at any time, so the same crash behaviour as the card.
- Byte mode (`,bytes`) serves *ordinary host files* a character per word: not a V32DFS volume, but a plain file system
  image for a future reader (FAT), or, for a single text file, `TYPE`-like access. Not worth a device on its own.

**2. A console on the host terminal (class char).** `serial:stdio` as a second output for the shell (a log or a remote
console), and the host's typed lines as input. Useful for development: scripting V32DOS from a host without the v32kbd
device. It is a stream, so it hooks at `putc` and the keyboard queue (`kbd_update`/`set_pump`), not at the file
system. Small, but it needs the shell to accept a source other than the keyboard.

**3. A boot or install source.** A read-only block channel (`,ro`) holding a V32DFS image could be the install disk
(like B:) on a machine with no BIOS: SETUP's source is just "a device".

**4. Network (class socket).** Not implemented in v32dev; V32DOS would get it through a driver once it exists.

## Partition-table types

The table has the types NONE 0, DFS 1, V32DEV 2 (patch 19 made 2 real). The exploration suggests **no new type is
needed for the above**: the channels are described by the mailbox header, not by the partition table, and a host file
volume is a *device* (H:), not a region of the card. What would justify a new type is only a V32DFS volume that
*lives inside a mailbox-served file* addressed from the card; there is nothing on the card to point to, so no.
If a table entry is wanted anyway so that tools see what is taken, type 2 already says it, once.

## Decisions for the user

1. Build **H:** (idea 1) first? It needs a device number, the `V32DEV.SYS` driver and a few API members (API 11).
2. Device table: one fixed extra device, or the dynamic table at the same time?
3. Is the serial console (idea 2) wanted, and as input too?
4. Can `v32mem` and the host tool share a card file with a running patched emulator? PROTOCOL.md says not safely:
   the usual flow would be `v32dev.py serve game.memc --ch0 storage:disk.img` with the card prepared beforehand.
