# BYTEADDR.SYS — byte addressing for v32DOS

A Vircon32 memory card is 262,144 **words** of 32 bits, and v32DOS used to keep
one character in each word: three bytes in four were wasted. `BYTEADDR.SYS`
stores **four characters to a word** and addresses files **by the byte**, so the
same card holds four times as much (about 1 MB of files instead of 250 KB),
and so does the RAM disk (512 KB instead of 128 KB).

|                      | word-addressed (V32DFS 1) | byte-addressed (V32DFS 2) |
|----------------------|---------------------------|---------------------------|
| card, usable         | 249,640 words             | 1,034,656 bytes           |
| RAM disk, usable     | 118,568 words             | 510,368 bytes             |
| directory entry      | 65 words                  | 18 words                  |
| `start`, `size`      | words                     | bytes (any alignment)     |
| header version word  | 1                         | 2                         |

## Turning it on

Put this in `CONFIG.SYS`, in the root of the boot device:

```
DEVICE=BYTEADDR.SYS            MEM: and RAM:
DEVICE=BYTEADDR.SYS /MEM       only the memory card
DEVICE=BYTEADDR.SYS /RAM       only the RAM disk
```

or type `BYTEADDR ON [/MEM] [/RAM]` at the prompt (`BYTEADDR` alone shows the
state). The install disk's own `C:\CONFIG.SYS` has the line already, so a
cartridge that boots from `CART:` comes up with the driver on.

With the driver on, **FDISK**, **FORMAT** and the automatic preparation of a
blank card make byte-addressed volumes:

```
FORMAT MEM:        the driver's default
FORMAT MEM: /B     byte-addressed (error if the driver is off for MEM:)
FORMAT MEM: /W     word-addressed: readable on a v32DOS without the driver
```

`DIR`, `FREE` and `FDISK` then count **bytes** on such a volume (`words` on the
other kind). Everything else — `COPY`, `EDIT`, `BASIC`, `TYPE` — is unchanged:
only the storage layer knows.

## CONFIG.SYS

`CONFIG.SYS` was shipped on the install disk but never read. It now is, at every
boot, before the device list and before `AUTOEXEC.BAT`:

```
REM comment           (a line starting with ; is a comment too)
DEVICE=<device>:      the default device once booted (the old line, e.g. DEVICE=MEM:)
DEVICE=BYTEADDR.SYS [/MEM] [/RAM]
```

A path may precede the driver (`DEVICE=C:\BYTEADDR.SYS`); the name is what
counts. An unknown driver prints `Bad or missing driver`, any other line
`Unrecognized command in CONFIG.SYS`, and the boot goes on.

**The driver is built into the cartridge.** `DEVICE=BYTEADDR.SYS` switches the
built-in driver on, like a DOS with its drivers compiled in. `C:\BYTEADDR.SYS`
on the install disk is its manual, so the line has a file to name. (The
console could run driver code read from a file, because RAM is executable; it
is the toolchain that has no loader yet. See *The driver table* below.)

## Old cards, new cards, locked cards

* A volume keeps the format it was prepared with. A **word-addressed card is
  never touched** by the driver and works with it on or off.
* A **byte-addressed card is locked while the driver is off**: it mounts, but
  every file operation says `MEM: is byte-addressed: BYTEADDR.SYS is not
  loaded`. It is still the boot device, and `CONFIG.SYS` is still read from it
  — that is how the `DEVICE=` line gets found — so the usual setup, with
  `CONFIG.SYS` on the card itself, just works. If you ever lock yourself out
  (the line removed, `CONFIG.SYS` missing), type `BYTEADDR ON`.
* To **convert** a card: `COPY` its files to `RAM:`, `FORMAT MEM: /B`, `COPY` them
  back. (From a host: `v32mem extract` / `format --byteaddr` / `insert`.)
* The RAM disk is always empty at boot, so with the driver on for `RAM:` it is
  simply made byte-addressed. `BYTEADDR ON /RAM` typed later leaves a RAM disk
  that has files on it alone until you `FORMAT RAM:`.

## What is the same, and what is not

* **Bytes are 0–255.** Characters above that are stored modulo 256. Nothing
  v32DOS writes (text, BASIC, the editor) is affected.
* The directory still has 192 entries and paths are still 62 characters.
* A file is still held **whole in RAM, one character per word, while open**,
  so the largest file you can open is set by free console RAM, not by the card.
  What grew is how many files fit.
* On a byte-addressed card the header (words 0–23) is unchanged in form, so any
  v32DOS can recognize the card and see that it is version 2.

## On-card format (V32DFS version 2)

```
words 0..19    game signature "V32DOS DISK V1", zero padded   (as version 1)
words 20, 21   magic "V3DF" = 0x56334446, version = 2
words 22, 23   reserved
words 24..3479 192 directory entries of 18 words:
                 16 words  path, 4 characters to a word, low byte first, NUL padded
                  1 word   start, in BYTES from the first byte of the card
                  1 word   size in BYTES; -1 is a directory; an empty path is free
from byte 13,920 (word 3,480): file data, each file one contiguous run of bytes
               (byte n lives in word n/4 at bits 8*(n%4)); first fit; no alignment
```

## The driver table

fs.c, config.c and the prompt no longer name BYTEADDR. A driver is a
`struct dos_driver` (`src/driver.c`): its file name, its prompt command, its
on-card `format` word, `per_word`/`data_start`/`unit`, and function pointers
`load`, `serves`, `read`, `write`, `read_dir`, `write_dir`, `show`, `run`.
Drivers are **registered** at boot (`drv_register_all`) and **loaded** by a
`DEVICE=` line or their command. Then:

* `DEVICE=NAME` finds the driver by file name (path and `.SYS` optional) and
  calls `load`; an unknown name is still `Bad or missing driver`.
* A volume's header version picks its driver, if any (`dos_driver_for_format`);
  with that driver not loaded the volume is locked, as before.
* `FORMAT`, `FDISK` and blank-card preparation use the loaded driver that
  `serves` the device (`dos_driver_serving`).
* A driver's `command` (BYTEADDR) is run from the command line by
  `dos_driver_command`.

A driver loaded from a file will fill in the same struct and call
`dos_driver_register`. Behaviour is unchanged by this refactor.

## Host tool

`tools/v32mem.c` understands both versions by itself. `v32mem format IMAGE
--byteaddr` makes a version 2 image; plain `format` still makes version 1.

## Changes in the source

| file | change |
|------|--------|
| `src/byteaddr.c` (new) | packed read/write with read-modify-write at the edges, the packed directory, driver switches, `BYTEADDR` command |
| `src/config.c` (new) | `CONFIG.SYS` reader and `DEVICE=` handling |
| `src/fs.c` | per-device mode (`dfs_bmode`, `dfs_locked`), unit-aware `dfs_read`/`dfs_write`/`dfs_total`/free space, v2 mount/format, `BYTEADDR.SYS` on the install disk, boot with a locked card |
| `src/cmds.c` | `FORMAT /B /W`, units in `DIR`/`FREE`/`FDISK`, lock messages, `HELP` |
| `v32dos.c` | new constants, includes, `CONFIG.SYS` run before the banner, `BYTEADDR` command |
| `tools/v32mem.c` | version 2 support |

**Also fixed:** `dfs_find_room` looped forever when an *empty* file sat at the
start of the data area and another file was then saved (an empty file's entry
matched the same start again and again). Entries with no data are now skipped.
