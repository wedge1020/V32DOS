# Partitions, settings and the boot sector (card layout v4)

A V32DOS memory card is either **plain** (one volume, as before) or
**partitioned**: a **settings block** for the BIOS, a boot sector, which holds a
partition table and optionally a **boot image** for the BIOS, and volumes. This
is the layout the V32BIOS `docs/BOOT.md` proposed (boot pointer in words 22–23,
boot sector `V32B`, a partition table, a settings block); this file fixes the
details and says what V32DOS does with it. **Layout v4** (header version 4)
replaced version 3: the settings block moved from the card's end to word 24, the
table grew from 4 to 16 entries, volumes have any size, and the card's last
16384 words are reserved for v32dev. V32DOS is unreleased, so a version-3 card
is simply not recognized (partition it again).

`FDISK` (key **P**) lays a card out, (key **T**) prints its partition table (entries, volumes, addressing, first word, size), `SYS` installs a boot image, `v32mem
partition` / `v32mem sys` do the same from a host. `examples/bootsim.c` is the
BIOS side, as a cartridge you can run against a card image.

## The card, word by word

| words | |
|------:|-|
| 0–19 | the signature `V32DOS DISK V1`, zero padded (every volume has its own) |
| 20, 21 | magic `V3DF` (0x56334446), version: **1** word-addressed volume, **2** byte-addressed volume, **4** partitioned card; in a volume's header also **5**, a compressed volume (see [SPACESAVE.md](SPACESAVE.md)) |
| 22, 23 | **boot pointer**: word offset of the boot sector (88), its size in words. **0, 0 on a plain card** |
| 24 … | on a plain card the directory begins here (no settings block: there is no room) |
| 24 … 87 | on a partitioned card the BIOS's **settings block** (`SET_START`, `SET_WORDS` = 64), below |
| 88 … 4183 | the boot area: room for the boot sector, 4096 words at most (`BOOT_START` = 88) |
| 4184 … | the partitions (`PART_FIRST` = 88 + 4096) |
| 245760 … 262143 | **v32dev's mailbox**, 16384 words (`CARD_V32DEV`): V32DOS never writes it, partitioned or not; a plain volume ends at word 245760 (`CARD_USABLE`) |

A BIOS decides what it has with the header alone: words 20–21 must be
`V3DF` / 4, word 22 = 88, word 23 between 136 and 4096, and the sector's first
word `V32B`. Anything else is "no boot sector" and the next device is tried.
A plain card has pointer 0.

## The settings block

Words 24–87, BIOS-owned: V32DOS only keeps it (FDISK, SYS and `v32mem`
preserve it; a card that was plain or damaged gets 64 zero words). It makes SETUP persistent
once the BIOS reads it at boot and writes it on "Save".

| word | meaning |
|-----:|---------|
| 0 | magic `V32C` (0x43323356); anything else: no settings saved, use the defaults |
| 1 | version (1) |
| 2 | `n`, the number of settings stored (at most 56) |
| 3 … 3+n−1 | the settings, in the BIOS's own numbering (`S_TIMEFMT` … `S_CHIME`: an index into each setting's choices) |
| 59–62 | reserved, 0 |
| 63 | checksum: the sum (mod 2³²) of words 1–62; a block that fails it is ignored |

Settings above `n` keep their defaults, so a newer BIOS can add settings without
a new version.

Setting numbers (the index after word 3) are shared out so that firmware which shares the card keeps out of each other's way:

| numbers | owner |
|--------:|-------|
| 0–17 | V32BIOS (`S_TIMEFMT` … `S_CHIME`, `NUM_SETTINGS` = 18) |
| 18–31 | reserved for V32BIOS |
| 32–55 | reserved for v32nix / V32Firmware (v32nix `docs/FIRMWARE.md`: 32 `S_NIX_ROOT`, 33 `S_NIX_HOME`, 34 `S_NIX_FAULT`) |

**Unknown numbers are kept.** Loading reads only the numbers a BIOS knows. Saving writes its own and keeps the rest: when the block
on the card is sound (magic, version 1, checksum, `n` ≤ 56), `n` stays the larger of its old value and the BIOS's own count, and the
words of the settings it does not know stay as they were; the checksum is written last. (V32BIOS before 20261122 wrote `n` = 18 and
zeroed the rest: `bios/tests/settings.sh` checks it.)

## The boot sector

8 header words, the partition table (16 entries of 8 words), then the payload:

| word | meaning |
|-----:|---------|
| 0 | magic `V32B` (0x42323356) |
| 1 | version: **1** fixed address (the proposal's), **2** relocatable (below) |
| 2 | load address in RAM; **0 in version 2: the BIOS chooses** |
| 3 | payload length in words; **0: there is no boot image** (the sector holds only the table) |
| 4 | entry: an absolute address in version 1, **an offset from the load address in version 2** (always 0 today) |
| 5 | checksum: the sum (mod 2³²) of the payload words |
| 6, 7 | reserved, 0 |
| 8–135 | the partition table: 16 entries of 8 words (`BOOT_PARTS`) |
| 136 … | the payload (`BOOT_HEADER` = 136) |

A table entry is `type, first word, length in words, flags, 4 reserved`. Types:

| type | |
|-----:|-|
| 0 | unused |
| 1 | a V32DFS volume |
| 2 | **v32dev's mailbox** (the card's last 16384 words; FDISK and `v32mem` enter it, so that any tool can see what is taken) |
| 3 | a **boot image area**: room for a boot image too large for the boot sector (below) |
| 4 | a **v32nix volume** (the v32nix operating system's file system; it is not a V32DFS volume: V32DOS neither reads, mounts, formats, checks nor defragments it; requested by v32nix as VN-1, 2026-11-07) |

V32DOS makes the volumes `MEM:`, `MEM2:` ... `MEM8:` out of the first eight
**mountable** type-1 entries, **in table order** (so an unused first entry does not leave `MEM:` empty); further
type-1 entries are left alone (the table has 16). An entry is mountable (`mod/partok.h`, shared by the
kernel and FDISK's `T`) when it lies between the end of the boot sector and word 245760, **overlaps no type-2, type-3 or
type-4 entry** (a v32dev partition anywhere on the card is v32dev's, not just the one at the end; a boot image area and a
v32nix volume are not V32DFS space either) and overlaps no earlier volume; `T` shows the others as "ignored".
Flags are 0. Types 5 and up are free for further systems; every tool leaves an entry of a type it does not know alone (FDISK,
`v32mem` and the kernel already do), and a type-4 entry is one of those as far as V32DOS goes. `v32mem partition` and FDISK's P
never make overlapping entries. A card with a type-4 entry and no type-1 one is valid: V32DOS then has no `MEM:`
(FDISK's `MEM:` line says "partitioned card, no volume"), and V32BIOS finds nothing to boot on it unless it holds a boot image.

Each volume is a complete V32DFS volume that begins at its first word: its own
signature, magic, version (1 or 2), reserved words (0), the 192-entry
directory and the data. Everything in `docs/BYTEADDR.md` holds for it, with
word 0 meaning the volume's first word. A volume that is all zero is "blank"
and is formatted on its first write, like a blank card.

**Sizes** are free: `FDISK` asks for the size of each volume (words, or `K` for
1024 words, at least 16K; ENTER is an equal share of what the sized ones leave),
and `v32mem partition card 64K,*,32K` does the same (`v32mem partition card 3` is
three equal volumes). A card has 241,576 words between `PART_FIRST` and the
mailbox.

## The boot image area (type 3)

The boot sector holds at most 3960 words of image. A larger image (the biggest on a card or disk is what the BIOS can
hold in RAM: about 124,000 words from a host disk) goes into a **boot image area**: a table entry of type 3 whose
words are an 8-word header, laid out like the boot sector's first eight (`V32B`, version, load address, payload length,
entry, checksum, 0, 0), then the **same payload** a boot sector carries (below). The boot sector then has payload
length 0 ("no image of its own"); the BIOS looks for the first type-3 entry that lies above `PART_FIRST` and inside
the card (or disk) and takes the image from there. An image in the boot sector wins over one in an area. An area is
made when the layout is made (`FDISK` P or D: type **B** instead of a size and then the area's size, one at most, at
least 1K; `v32mem partition IMAGE 64K,@16K,*`; `disk_partition` with `mode[i]` 2) and starts empty. The volumes
are the type-1 entries as before; V32DOS does not mount a volume that overlaps an area.

`SYS file` puts an image into the boot sector if it fits, else into the area (and says so); `SYS` shows where it is;
`SYS /R` clears both. `SYS DISK: file` (or `SYS file DISK:`) does the same for a host disk (any of its volumes names
it), through the API calls `disk_read` / `disk_write` that reach the whole disk; the BIOS boots it with `DISK:`
(V32BIOS `docs/BOOT.md`). The payload is written first and the header that makes it valid last, so an interrupted
install leaves the old state.

## The boot image

A boot image is a **relocatable module**, the same file V32DOS uses for its own
drivers and programs (`docs/MODULES.md`) but of kind 3 and built with
`v32mod -b`. It is an ordinary v32c program that runs with **nothing beneath
it**: no V32DOS, no `os` table, no libc (the BIOS gives it the CPU, RAM zeroed
but for BOOTINFO word 0 (below), and the stack, as it does a cartridge). It may use globals, string literals,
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
   words from word 88 + 136 somewhere safe; check that their sum is word 5.
2. Pick the **load address** `L` (word 2 if it is not 0): at least 0x1000, with
   room for `nimage + ndata` words below the stack. The globals go right behind
   the image: `D = L + nimage`.
3. Copy the image to `L`; zero the `ndata` words at `D` (they are zero already
   once the BIOS has cleared RAM, as it does for a cartridge).
4. For each code relocation index `i`: `image[i] += L − 0x20000000`. For each data
   relocation index `i`: `image[i] += D`.
5. Do for a cartridge what the BIOS does (RAM zeroed, BOOTINFO word 0 written, sound and drawing state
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

The boot area holds 4096 words, 136 of them the header: **at most 3960 words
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
  `MEM:`, the whole card up to word 245760; a version-4 card is read through its
  boot sector and each of the first eight type-1 partitions is mounted as a volume. A damaged boot
  sector makes `MEM:` "another program's card": nothing is written to it.
* **Names**: `MEM:` (also `M:`, `MEMCARD:`), `MEM2:` (`M2:`), `MEM3:` ... `MEM8:`.
  They work wherever a device does: `DIR MEM2:\`, `COPY X MEM3:\Y`, `MEM4:`,
  `DEVICE=MEM2:` in `CONFIG.SYS`.
* **Byte addressing** is per card: `BYTEADDR.SYS` serves `MEM:` and so also
  `MEM2:`…`MEM8:`; each volume is word- or byte-addressed as it was formatted.
* **FDISK**: `P` partitions the card (`0` = one plain volume with no boot area,
  `1`–`4` = a settings block, a boot sector and that many volumes of the sizes you
  type, or equal shares), keeping a boot image and the BIOS settings that are
  already there and losing every file. `M`, `2`, `3`, `4` and `R` format one volume.
  The cartridge's `CONFIG.SYS` with `DEVICE=BYTEADDR.SYS` makes a volume
  byte-addressed, as for any other FORMAT.
* **FORMAT MEM2:** and the rest work on one volume. Formatting the first volume of
  a partitioned card leaves the table and the boot image alone.
* The v32dev mailbox at the end of the card is never written by V32DOS
  (`v32mem` too); the settings block is only ever kept.
* **An older V32DOS** does not know version 4: it takes the card for blank and
  would format it on the first write. Do not use a partitioned card with an older
  cartridge.

## Host disks

A host disk (V32DEV, `docs/V32DEV.md`) can use the same layout: signature, header (version 4), the boot sector at word 88
and type-1 entries from word 4184. `FDISK D` writes it. The boot sector has no boot image of a host disk's own that
the BIOS could load: a host disk is mounted by V32DOS once V32DEV.SYS runs, so it can't start the machine by itself.
`BOOT=D:` in the CONFIG.SYS of the card or cartridge the machine started from makes the partition the boot device
afterwards (see V32DEV.md).

## From the host

```
v32mem partition card 3 [--byteaddr]     # 3 equal volumes (0: one plain volume)
v32mem partition card 64K,*B,32KW         # sizes; a trailing B or W: that volume byte- or word-addressed
v32mem partition card 64K,*,32K          # sizes: words or K; * = an equal share of the rest
v32mem partition card 64K,%*             # %SIZE: a v32nix volume (type 4, left blank); @SIZE: a boot image area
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

## Booting from V32BIOS

V32DOS does not need V32BIOS; without it, it boots from CART: (or the card).
With V32BIOS the pair adds two things:

- **B: / BIOS:** a read-only V32DFS volume inside the BIOS ROM (built from
  `bios/romvol/` by `bios/tools/mkromvol.sh`). V32BIOS leaves its address in
  RAM word 0x003FFFFF (the top of RAM, which the stack never writes before
  V32DOS has read it) when it hands over; V32DOS validates the header
  (`V32R`, version 2) and mounts it. Without V32BIOS, B: reports "not present".
- **A kernel in the BIOS ROM** (boot device `BIOS:` in the BIOS setup).
  `bios/tools/embedkernel.sh` assembles the DOS asm at the BIOS base behind a
  window of padding and merges the BIOS code into that window (`v32link`), so
  the kernel runs in place: no loader, no copy to RAM. The kernel sits at
  0x10010000 and uses about 44% of the 1M-word BIOS ROM.

- **C: for the kernel in the BIOS ROM.** That kernel has no files of its own to show as C: (no modules, no compiler:
  six stubs). The cartridge therefore ends with a data volume, the install disk as a byte-addressed V32DFS volume in
  the format of B: (`tools/mkcartvol.sh` stages and builds it, the Makefile appends it to the assembly with
  `datafile "cartvol.bin"`, so it is the last thing in the program ROM; `make cart` and `make opt` both do it). Its
  header is the one of B: (`V32R`, version 2, 8 words), and two words follow the volume: the block's length in words and
  `V32C`. The kernel (`src/fs.c` `dfs_mount_cartrom`) runs only when it is inside the BIOS: it reads the `CAR_Connected`
  and `CAR_ProgramROMSize` ports, checks `V32C` in the last word of the program ROM (0x20000000 + size - 1), finds the
  header, validates it and mounts the volume as `C:` through the same read path as B:. No cartridge, another cartridge,
  or one without the block: the six stubs as before. The kernel inside the cartridge is not touched (it has C: built
  in). The volume holds `\DOS` (every command, SETUP.COM, CC.BAT, V32AS.BAT), `\CC` (CC.COM, V32AS.COM, the samples),
  `\INC`, `\GAMES` (when `games/ZORK1.Z3` is there), README, HELP, CONFIG.SYS, AUTOEXEC.BAT: about 560 K words, so
  the cartridge is 2.2 MB bigger. Sizes on it are in bytes (it is byte-addressed). Needs python3 at build time
  (`bios/tools/stageromvol.py`); without it, or without `make mods` and `make cc` done, the build says so and appends
  nothing. `tests/run-rom.sh` runs the sessions with this kernel (`tests/mkcard-rom.sh`: the card's settings put MEM:
  first in the boot order; goldens in `tests/golden-rom/`; every session but 04, which needs a bigger card).

Boot device order for V32DOS: a ready (or locked, byte-addressed) MEM: volume,
else B: when the kernel itself runs from the BIOS, else C:. B:\AUTOEXEC.BAT
runs `SETUP /P`.

## The fault vector

A program can ask V32BIOS to hand hardware errors to it instead of showing the error screen (requested by v32nix as VN-2, 2026-11-07, for its kernel's fault handling). The cells, at the top of RAM:

| address | |
|--------|-|
| 0x003FFFC0 | BOOTINFO word 0, written by the BIOS when it starts the program: `0x4E495807`. Top three bytes `4E 49 58` ("NIX"), low byte = capability bits: bit 0 = the BIOS honours the vector, bit 1 = it needs `TRAP_KEY`, bit 2 = word 1 holds the boot device. Test the bits, not the whole word; bit 0 clear or the top bytes not `NIX`: no vector |
| 0x003FFFC1 | BOOTINFO word 1 (when bit 2 is set): the device the BIOS booted, as in `S_BOOT1..4`: 1 CART, 2 MEM (the card's boot image, or the BIOS's kernel for the card's volumes), 3 BIOS (the kernel in the BIOS ROM), 4 DISK (a v32dev host disk). An older BIOS leaves it 0. Requested by v32nix, 2026-11-22, so a started program knows where it came from |
| 0x003FFFEC | `TRAP_KEY`: `TRAP_VECTOR` XOR `0x4E495846` ("NIXF"). The vector counts only with a matching key. Write it whenever you arm the vector (a BIOS without bit 1 ignores it) |
| 0x003FFFED | `TRAP_STACK`: the top of the stack the handler runs on; 0 = the BIOS's scratch stack (0x003FFF8F) |
| 0x003FFFEE | `TRAP_VECTOR`: the address of `int handler (void)`; 0 = none (the error screen, as always) |
| 0x003FFFEF | the BIOS's own cell; do not use |
| 0x003FFFF0..3 | R0..R3 as the CPU left them: error code, address after the instruction, the instruction, its immediate |

On an error with `TRAP_VECTOR` set and `TRAP_KEY` matching, the BIOS clears both, switches SP/BP to `TRAP_STACK`, calls the handler and jumps to the address it returns (0: the error screen). The program arms the vector again when it wants it again. R4..R13 are as the program left them (the CPU resets only SP and BP). The machine as the cartridge finds it is unchanged but for BOOTINFO words 0 and 1. Test cart: `bios/tests/carts/trapvec.c` (self-checking: `sh bios/tests/trapvec.sh`).

**Why the key.** The cells lie in the top 64 words of RAM, where the boot stack starts (SP = BP = 0x003FFFFF), and all of RAM belongs to the program. A program that never heard of the vector but uses more than 17 words of stack leaves junk in `TRAP_VECTOR`; without the key the BIOS would call that junk instead of showing the error screen (`bios/tests/carts/trapdeep.c`). With it, junk is taken for a vector with probability 2⁻³². A program that does arm the vector must still keep its stack below 0x003FFFC0 from then on (v32nix does): a frame that reaches the cells overwrites them, and the error screen shows. Read BOOTINFO word 0 before the stack gets deep.
