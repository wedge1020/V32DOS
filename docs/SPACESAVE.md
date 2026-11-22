# SPACESAVE.SYS -- compressed volumes

SPACESAVE.SYS compresses a **whole volume** of the memory card. A compressed volume is a partition whose header
says format 5; inside it V32DOS finds a normal V32DFS volume of several times the card words, word- or
byte-addressed as you choose. Nothing above the storage layer knows: `COPY`, `EDIT`, `BASIC`, `ZM`, `ASM` just see a
bigger disk. A volume of 64K words made 3:1 holds 194,000 words, and the Zork story file (48K words) takes 8K.

```
DEVICE=SPACESAVE.SYS          (CONFIG.SYS)   or   SPACESAVE ON   at the prompt

FORMAT MEM2: /S               compressed 3:1 (word-addressed inside)
FORMAT MEM2: /S4 /B           4:1, byte-addressed inside (a byte volume compresses ~2:1 on top of its 4:1)
FORMAT MEM2: /S0              back to a plain volume
FORMAT MEM2:                  a compressed volume stays compressed (and keeps its inner addressing)
SPACESAVE                     the driver and every compressed volume: size, ratio made for, fullness, ratio now
```

`/Sn` is the ratio the volume is **made for**, 2 to 6: its logical space is n times the words it can really hold
when the data compresses n:1. Text and program files (one byte per word in a word-addressed volume) compress 4:1 to
8:1; a byte-addressed volume has already packed four to a word, so it gains about 1.5:1 to 2:1 from compression.

## Rules and limits

* **A volume of a host disk can be compressed** (`FORMAT D: /S`, V32DEV.SYS, API version 15), by the same layer as a card
  volume; the container lives in that volume's part of the host image. The mailbox protocol is unchanged.
* **The boot volume cannot be compressed.** `CONFIG.SYS` is read before any driver is loaded, so the volume you
  boot from stays plain (FORMAT refuses). Boot from a word-addressed `MEM:` and keep the compressed volumes
  `MEM2:`..`MEM8:`. Without the driver a compressed volume is *locked* ("compressed volume (needs SPACESAVE.SYS)").
* **Free space is an estimate, and `FREE` shows why it differs from "usable".** `of N usable` is the volume's size at the
  ratio it was made for (say 6:1); `free` is projected at the ratio your files actually get (text and code often
  manage 2-3:1), so free + the files' size is usually well below usable. `FREE` prints the files' size too.
* **Free space is an estimate.** DIR and FREE show the smaller of the logical space left and what the card has
  room for at the compression got so far. A file that does not fit is refused when it is closed (`Disk full`) and
  nothing of it is recorded. A volume of data that compresses worse than it was made for fills early.
* **A power cut while a block is being rewritten can damage that one block** (and, during the rare
  defragmentation, one block being moved). The map is rewritten after the data, so a cut before that loses only the
  write in progress. Back up what matters.
* Data is compressed block by block; there is no background recompression. Four decoded blocks are kept in memory
  (a write-back cache): a block is compressed and stored when it is pushed out of the cache, when a file is closed
  and before every prompt (`layer_sync`, `poll`), so a block is compressed once however many small writes reach it,
  and writing a block the way it already is costs a decode, not a compression. A program that writes the volume and
  is stopped by a power cut before its file is closed loses that file, as on any volume.
* **Deleting a file does not give its room on the card back** at once: its units keep their data (compressed) until they are
  written again. `DEFRAG` on the volume clears the free space (a block of zeros takes no room) and gathers the files, whose
  free space scatters inside the compressed volume as on any other (`docs/COMMAND.md`, CHKDSK and DEFRAG).
* The v32dev mailbox and boot sector are not part of any volume and are never touched.

## From the host

`v32mem` unpacks a compressed volume when it selects it and packs it again when it saves, so `list`, `insert`,
`extract`, `delete` and `format -p N` work on it like on any volume (`v32mem parts` says `[compressed]`). If the
files you insert compress worse than the volume was made for, the save is refused ("do not fit").

```
v32mem partition card 64K,*     # then in V32DOS: FORMAT MEM2: /S
v32mem list    card -p 2
v32mem insert  card zork1.z3 '\ZORK1.Z3' -b -p 2
```

## The format (version 5)

All words are 32 bits, offsets in words from the start of the partition.

| words | meaning |
|-------|---------|
| 0..19 | the game signature, as in every V32DFS volume |
| 20, 21 | magic `V3DF`, **5** |
| 22, 23 | 0 |
| 24 | `SPSV` (0x56535053) |
| 25 | layout version, 1 |
| 26, 27 | block size B = 256 words, cluster size C = 8 words |
| 28, 29 | number of blocks, number of clusters |
| 30, 31 | position of the block map (32), position of cluster 0 |
| 32.. | the block map, one word per block; then the clusters |

The volume holds a **logical space** of `nblk * 256` words, which is a complete V32DFS volume (signature, header,
directory, files) at logical word 0. Geometry for a partition of `S` words made for ratio `r`:
`nblk = r*(S-32)/(256+r)`, `ncl = (S-32-nblk)/8`.

Every 256-word block is stored on its own in a run of clusters. A block map word:

| bits | meaning |
|------|---------|
| 0..19 | first cluster of the run |
| 20..25 | clusters in the run; **0: the block is all zero and takes none** |
| 26..27 | 0 raw words (incompressible), 1 LZ over one byte per word (every word was 0..255), 2 LZ over four bytes per word |

LZ is an LZSS: a flag byte then 8 items, bit 0 a literal byte, bit 1 a match of two bytes (`b0 = len-3 | (dist&3)<<6`,
`b1 = dist>>2`: lengths 3..66, distances 1..1023). A block's bytes are packed four to a word, low byte first. A
block that does not shrink below 256 words is stored raw.

Writing a block frees its old run, finds a run of free clusters (first fit from where the last one was found), and
writes the data before the map word, so a block is never half-referenced. If no run is long enough but the free
clusters add up, the stored blocks are packed down to the start of the cluster area first.

## In the source

* `mod/ss_core.h` -- the whole volume engine: LZ, block map, cluster runs, logical read/write. Included as one source by
  the module, by `tools/v32mem.c` and by `examples/sstest.c` (a PC test: random mixed writes against a reference,
  reopen, the card filling up, compaction; `cc -O1 -o sstest examples/sstest.c && ./sstest`).
* `mod/spacesave.c` -- SPACESAVE.SYS: a *layer driver* (API 7, `struct dos_driver`'s `layer_*` members).
* `src/fs.c` -- `dfs_layer[]`: every raw read and write of a compressed volume goes through the layer; mounting
  a version 5 volume attaches the layer and then mounts the volume inside it; `dfs_format` makes, keeps or drops
  the container; a write the card cannot take sets `dfs_io_error`, which `dos_fclose` turns into `Disk full`.
