# Partitions and the boot sector

A V32DOS memory card is either **plain** (one volume, as before) or
**partitioned**: a boot sector, which holds a partition table and optionally a
**boot image** for the BIOS, and up to four volumes. This is the layout the
V32BIOS `docs/BOOT.md` proposed (boot pointer in words 22–23, boot sector
`V32B`, a four-entry partition table, the last 64 words kept for the BIOS's
settings); this file fixes the details the proposal left open and says what
V32DOS does with it.

`FDISK` (key **P**) lays a card out, `SYS` installs a boot image, `v32mem
partition` / `v32mem sys` do the same from a host. `examples/bootsim.c` is the
BIOS side, as a cartridge you can run against a card image.

## The card, word by word

| words | |
|------:|-|
| 0–19 | the signature `V32DOS DISK V1`, zero padded (every volume has its own) |
| 20, 21 | magic `V3DF` (0x56334446), version: **1** word-addressed volume, **2** byte-addressed volume, **3** partitioned card |
| 22, 23 | **boot pointer**: word offset of the boot sector, its size in words. **0, 0 on a plain card** |
| 24 … | on a plain card the directory begins here; on a partitioned card the **boot sector** |
| 24 … 4119 | the boot area: room for the boot sector, 4096 words at most |
| 4120 … | the partitions (`PART_FIRST` = 24 + 4096) |
| 262080 … 262143 | the **BIOS's block**: V32DOS never writes it (`CARD_CMOS_WORDS` = 64) |

A BIOS decides what it has with the header alone: words 20–21 must be
`V3DF` / 3, word 22 = 24, word 23 between 40 and 4096, and the sector's first
word `V32B`. Anything else is "no boot sector" and the next device is tried.
A plain card has pointer 0.

## The boot sector

As in the proposal, 40 header words and then the payload:

| word | meaning |
|-----:|---------|
| 0 | magic `V32B` (0x42323356) |
| 1 | version: **1** fixed address (the proposal's), **2** relocatable (below) |
| 2 | load address in RAM; **0 in version 2: the BIOS chooses** |
| 3 | payload length in words; **0: there is no boot image** (the sector holds only the table) |
| 4 | entry: an absolute address in version 1, **an offset from the load address in version 2** (always 0 today) |
| 5 | checksum: the sum (mod 2³²) of the payload words |
| 6, 7 | reserved, 0 |
| 8–39 | the partition table: 4 entries of 8 words |
| 40 … | the payload |

A table entry is `type, first word, length in words, flags, 4 reserved`. Type 0
is an unused entry, **type 1 a V32DFS volume**. V32DOS makes the volumes
`MEM:`, `MEM2:`, `MEM3:`, `MEM4:` out of the type-1 entries, **in table
order** (so an unused first entry does not leave `MEM:` empty). A volume must lie
between the end of the boot sector and word 262080. Flags are 0; other types are
for other systems and V32DOS leaves them alone.

Each volume is a complete V32DFS volume that begins at its first word: its own
signature, magic, version (1 or 2), reserved words (0), the 192-entry
directory and the data. Everything in `docs/BYTEADDR.md` holds for it, with
word 0 meaning the volume's first word. A volume that is all zero is "blank"
and is formatted on its first write, like a blank card.

`FDISK` makes **equal** partitions, `(262080 − 4120) / N` words each. Nothing
in the format needs them equal.

## The boot image

A boot image is a **relocatable module**, the same file V32DOS uses for its own
drivers and programs (`docs/MODULES.md`) but of kind 3 and built with
`v32mod -b`. It is an ordinary v32c program that runs with **nothing beneath
it**: no V32DOS, no `os` table, no libc (the BIOS gives it the CPU, RAM zeroed,
and the stack, as it does a cartridge). It may use globals, string literals,
function pointers, structs, and the SDK's header functions that talk to the
console's ports.

The payload of a version-2 sector is the module's body, with its four counts in front:

| payload | |
|--------:|-|
| 0 | `nimage`: words of image (code and constants) |
| 1 | `ndata`: words of globals |
| 2 | `ncode`: how many code relocations |
| 3 | `ndatar`: how many data relocations |
| 4 … | the image, then the `ncode` code relocation indices, then the `ndatar` data relocation indices |

The relocation indices are positions in the image (0 … nimage−1). The image was
built to run from the cartridge, `CODE_BASE` = 0x20000000.

### What the BIOS does

1. Check the card header and the sector header as above; copy `payload length`
   words from word 24 + 40 somewhere safe; check that their sum is word 5.
2. Pick the **load address** `L` (word 2 if it is not 0): at least 0x1000, with
   room for `nimage + ndata` words below the stack. The globals go right behind
   the image: `D = L + nimage`.
3. Copy the image to `L`; zero the `ndata` words at `D` (they are zero already
   once the BIOS has cleared RAM, as it does for a cartridge).
4. For each code relocation index `i`: `image[i] += L − 0x20000000`. For each data
   relocation index `i`: `image[i] += D`.
5. Do for a cartridge what the BIOS does (RAM zeroed, sound and drawing state
   reset, SP and BP at the top) and **jump to `L` + the entry offset**.

The image begins with the start code v32c writes, `call init`, `call main`,
`hlt`: it initializes the globals, runs `main`, and halts when `main` returns
(a boot image that wants to keep running simply never returns from `main`).

Reference code, as it is in `examples/bootsim.c` (a cartridge that does 1–4, calls
`init` and `main` itself so as to get control back, and prints what
`mod/bootdemo.c` left in RAM):

```c
card_read_data((char *)hdr, 20, 4);                  /* V3DF, 3, 24, size */
card_read_data((char *)bs, hdr[2], 40);              /* V32B, ... */
card_read_data((char *)pay, hdr[2] + 40, bs[3]);     /* the payload */
/* sum of pay[] == bs[5] ? */
nimage = pay[0];  ndata = pay[1];  ncode = pay[2];  ndatar = pay[3];
data = LOAD + nimage;
for (i = 0; i < nimage; i++) code[i] = pay[4 + i];   /* code = (int *)LOAD */
rel = pay + 4 + nimage;
for (i = 0; i < ncode; i++)  code[rel[i]] += LOAD - 0x20000000;
rel += ncode;
for (i = 0; i < ndatar; i++) code[rel[i]] += data;
/* jump to LOAD */
```

Both ways of starting it (a jump to `L`, or `init` then `main` through the words
at `L+1` and `L+3`) are the same thing. The cartridge version of this was
checked against a card made by `FDISK` and `SYS`: all five words `bootdemo`
writes (a global pointer, a string literal, an array, a function pointer, a
call through it) came out right.

### Size

The boot area holds 4096 words, 40 of them the header: **at most 4056 words
of payload**, `nimage + ncode + ndatar + 4`. `SYS` says when an image does
not fit. A typical module costs about its image plus 2 words per address in it.

## Building and installing one

```
v32mod -b -o BOOTDEMO.SYS mod/bootdemo.c        # kind 3, API version 0
SYS C:\DOS\BOOTDEMO.SYS                         # in V32DOS, on a partitioned card
v32mem sys mycard BOOTDEMO.SYS                  # or from the host
```

`C:\DOS\BOOTDEMO.SYS` is built into the cartridge; it writes five words to RAM at
0x200000 and stops. `SYS` alone shows what is installed; `SYS /R` removes the
image (the volumes stay).

## What V32DOS does with a card

* **Mounting** (`dfs_mount_card`, at boot and when FDISK is run): a plain card is
  `MEM:`, the whole card up to word 262080; a version-3 card is read through its
  boot sector and each type-1 partition is mounted as a volume. A damaged boot
  sector makes `MEM:` "another program's card": nothing is written to it.
* **Names**: `MEM:` (also `M:`, `MEMCARD:`), `MEM2:` (`M2:`), `MEM3:`, `MEM4:`.
  They work wherever a device does: `DIR MEM2:\`, `COPY X MEM3:\Y`, `MEM4:`,
  `DEVICE=MEM2:` in `CONFIG.SYS`.
* **Byte addressing** is per card: `BYTEADDR.SYS` serves `MEM:` and so also
  `MEM2:`…`MEM4:`; each volume is word- or byte-addressed as it was formatted.
* **FDISK**: `P` partitions the card (`0` = one plain volume with no boot area,
  `1`–`4` = a boot sector and that many equal volumes), keeping a boot image that
  is already there and losing every file. `M`, `2`, `3`, `4` and `R` format one volume.
  The cartridge's `CONFIG.SYS` with `DEVICE=BYTEADDR.SYS` makes a volume
  byte-addressed, as for any other FORMAT.
* **FORMAT MEM2:** and the rest work on one volume. Formatting the first volume of
  a partitioned card leaves the table and the boot image alone.
* The BIOS's block at the end of the card is never read or written by V32DOS
  (`v32mem` too).
* **A V32DOS from before partitions** does not know version 3: it takes the
  card for blank and would format it on the first write. Do not use a
  partitioned card with an older cartridge.

## From the host

```
v32mem partition card 3 [--byteaddr]     # 3 equal volumes (0: one plain volume)
v32mem parts     card                    # partitions, boot image
v32mem list      card -p 2               # a volume other than the first: -p N
v32mem insert    card file '\X.TXT' -p 3
v32mem format    card -p 2               # one volume
v32mem sys       card BOOTDEMO.SYS       # or -r to remove
```

## The source

| file | what |
|------|------|
| `mod/dosapi.h` | the layout constants (`BOOT_*`, `PART_*`, `CARD_*`), the device numbers, API version 5 |
| `src/fs.c` | `dfs_base[]`/`dfs_span[]` (a volume's place on the card), `card_read_boot`, `dfs_mount_card`, `card_partition` |
| `src/cmds.c` | FDISK: the device list, `P` |
| `mod/sys.c` | the SYS program |
| `mod/bootdemo.c` | a boot image that checks its own relocation |
| `examples/bootsim.c` | the BIOS side, as a cartridge |
| `tools/v32mod.c` | `-b`, kind 3 |
| `tools/v32mem.c` | `parts`, `partition`, `sys`, `-p N` |
