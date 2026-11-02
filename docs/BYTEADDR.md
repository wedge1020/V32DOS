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
DEVICE=BYTEADDR.SYS            the memory card and the RAM disks
DEVICE=BYTEADDR.SYS /MEM       only the memory card (any of its volumes that is byte-addressed)
DEVICE=BYTEADDR.SYS /RAM       only the RAM disks
DEVICE=BYTEADDR.SYS /DISK      only the host disks (DISK: .. DISK8:, see V32DEV.md)
```

or type `BYTEADDR ON [/MEM] [/RAM] [/DISK]` at the prompt (`BYTEADDR` alone shows the
state). The install disk's own `C:\CONFIG.SYS` has the line already, so a
cartridge that boots from `CART:` comes up with the driver on.

**Addressing is a property of each volume**, kept in its own header, so one card can
mix them: a word-addressed boot volume (`MEM:`, with `CONFIG.SYS` and `AUTOEXEC.BAT`,
readable before any driver is loaded) beside byte-addressed ones (`MEM2:` ...), which
stay locked until the driver is on. `/MEM` says only that the driver serves the card:
every byte-addressed volume on it is read, and any volume may be made byte-addressed.
It does not change how a volume is formatted:

```
FORMAT MEM2:       the volume keeps the addressing it has (a blank one: word)
FORMAT MEM2: /B    byte-addressed (error if the driver is off for MEM:)
FORMAT MEM2: /W    word-addressed: readable on a v32DOS without the driver
```

A RAM disk is different: while the driver is on for `/RAM`, a RAM disk made at boot is
byte-addressed (`FORMAT /W` makes it word-addressed again). `FDISK`'s `P` asks for each
volume whether it is byte-addressed (when the driver is on). On the host,
`v32mem partition card 64K,*B,32K` makes the volume with the `B` byte-addressed and the
others word-addressed (`W` says word; `--byteaddr` is the default for sizes with neither);
`v32mem format card -p 2 --byteaddr` remakes one volume.

`DIR`, `FREE` and `FDISK` then count **bytes** on such a volume (`words` on the
other kind). Everything else — `COPY`, `EDIT`, `BASIC`, `TYPE` — is unchanged:
only the storage layer knows.

## CONFIG.SYS

`CONFIG.SYS` was shipped on the install disk but never read. It now is, at every
boot, before the device list and before `AUTOEXEC.BAT`:

```
REM comment           (a line starting with ; is a comment too)
DEVICE=<device>:      the default device once booted (the old line, e.g. DEVICE=MEM:)
DEVICE=BYTEADDR.SYS [/MEM] [/RAM] [/DISK]
```

A path may precede the driver (`DEVICE=C:\BYTEADDR.SYS`); the name is what
counts. An unknown driver prints `Bad or missing driver`, any other line
`Unrecognized command in CONFIG.SYS`, and the boot goes on.

**The driver is a file.** `C:\BYTEADDR.SYS` on the install disk is a real driver:
a loadable module (see [MODULES.md](MODULES.md)) that v32DOS reads into RAM,
relocates and runs when `DEVICE=` or the `BYTEADDR` command asks for it. Its
manual is `C:\BYTEADDR.TXT`.

* A **bare** name (`DEVICE=BYTEADDR.SYS`) is looked for in the root of the boot
  device, then on `C:\`, then in `C:\DOS`. A name with a path or device
  (`DEVICE=C:\BYTEADDR.SYS`, `DEVICE=M:\DRIVERS\FOO.SYS`) is taken as written.
* **A byte-addressed card cannot be read before the driver is in**, so the
  driver must be on `C:` or on a word-addressed volume. The card's own
  `CONFIG.SYS` *can* be read first, which is why it can name the driver that
  unlocks it: v32DOS keeps a small **placeholder** for BYTEADDR.SYS, enough to
  mount a version 2 volume and read its directory and bytes
  (`src/bootrd.c`, sharing `mod/bya_read.h` with the module). When the real
  driver registers it takes the placeholder's place, in the table and in every
  volume that was using it.
* The `BYTEADDR` command is `C:\DOS\BYTEADDR.COM`, a stub that says
  `V32COM DRIVER BYTEADDR.SYS`: running it loads the driver's file if it is not
  in memory yet, then runs the driver's command.
* There is no unload. A driver stays until the console is reset.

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

## Partitioned cards

On a partitioned card (see [BOOT.md](BOOT.md)) each volume, `MEM:` to `MEM8:`, is
word- or byte-addressed as it was formatted, independently. The driver is on or
off for the card as a whole: `BYTEADDR ON` (or `DEVICE=BYTEADDR.SYS`) serves
`MEM:` and with it every volume of the card. Offsets inside a volume are relative
to its first word, so nothing in the format changes.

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

A driver loaded from a file fills in the same struct (`mod/byteaddr.c`, `main`)
and calls `dos_driver_register` through the API table; a registration under the
name of a placeholder (`present` = 0) replaces it. `DEVICE=` on a name that is
not in the table at all loads the file anyway and uses whatever it registered.

## Host tool

`tools/v32mem.c` understands both versions by itself. `v32mem format IMAGE
--byteaddr` makes a version 2 image; plain `format` still makes version 1.

## Changes in the source

| file | change |
|------|--------|
| `mod/byteaddr.c` (new) | the driver, a loadable module: packed write, packed directory write, switches, the `BYTEADDR` command |
| `mod/bya_read.h` (new) | packed read and directory read, one source shared by the module and V32DOS's placeholder |
| `src/bootrd.c` (new) | the placeholder driver entry and `dfs_driver_replaced` |
| `src/driver.c` | the table; `present`; registration replaces a placeholder; `dos_driver_load` loads a placeholder's file |
| `src/config.c` | `CONFIG.SYS` reader and `DEVICE=` handling, now loading driver files |
| `src/fs.c` | per-device driver (`dfs_drv`, `dfs_locked`), unit-aware `dfs_read`/`dfs_write`/`dfs_total`/free space, v2 mount/format, `BYTEADDR.SYS` (binary) and `BYTEADDR.TXT` on the install disk, boot with a locked card |
| `src/cmds.c` | `FORMAT /B /W`, units in `DIR`/`FREE`/`FDISK`, lock messages, `HELP` |
| `tools/v32mem.c` | version 2 support |

**Also fixed:** `dfs_find_room` looped forever when an *empty* file sat at the
start of the data area and another file was then saved (an empty file's entry
matched the same start again and again). Entries with no data are now skipped.
