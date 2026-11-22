# Boot devices and the memory card boot layout

V32BIOS boots **CART:** (program ROM at 0x20000000, RAM zeroed but for BOOTINFO words 0 and 1, SP = BP = 0x003FFFFF) and **MEM:**: the boot
image of a partitioned card, started the same way. This is the layout, as **v32DOS makes it** and V32BIOS implements it
(card layout v4; v32DOS's `docs/BOOT.md` has the full details, `examples/bootsim.c` is a reference for the boot image
part). It is compatible with the v32DOS disk (DFS) layout, which uses words 0-19 (signature `V32DOS DISK V1`) and 20-21 (magic
`V3DF` and version: 1 or 2 a single volume, **4 a partitioned card**).

## Boot pointer (words 22-23)

| word | meaning |
|-----:|---------|
| 22 | word offset of the boot sector on the card (88); 0 = no boot sector (a plain card) |
| 23 | size of the boot sector in words (header + payload, 136 to 4096) |

## Settings block (words 24-87)

BIOS-owned, 64 words. This makes SETUP persistent when a partitioned card is present: read at boot, written on "Save"
(rewrite the whole block, keeping the settings this BIOS does not know; nothing else on the card is touched). Numbers 0–17 are
V32BIOS's, 18–31 reserved for it, 32–55 for v32nix / V32Firmware (V32DOS `docs/BOOT.md`, "The settings block").

| word | meaning |
|-----:|---------|
| 0 | magic `V32C` (0x43323356); anything else: nothing saved, use the defaults |
| 1 | version (1) |
| 2 | n, the number of settings stored (at most 56) |
| 3 ... | the n settings (`S_TIMEFMT` ... `S_BOOT4`; the fourth boot device was added last, so a block saved with n = 16 still reads right and leaves it at its default), each the index of a choice; settings above n keep their defaults |
| 59-62 | reserved, 0 |
| 63 | checksum: sum (mod 2^32) of words 1-62; ignore the block if it fails |

A plain card (pointer 0) has no room for it: the BIOS keeps its settings in RAM, as now.

## Boot sector (words 88 ...)

| word | meaning |
|-----:|---------|
| 0 | magic `V32B` (0x42323356) |
| 1 | version (1 fixed address, 2 relocatable module) |
| 2 | load address in RAM (at least 0x00001000, below the stack); 0 in version 2: the BIOS chooses |
| 3 | payload length in words (0: no boot image) |
| 4 | entry address (version 2: an offset from the load address) |
| 5 | checksum: sum of the payload words |
| 6-7 | reserved |
| 8-135 | partition table: 16 entries of 8 words: type, first word, length in words, flags, 4 reserved |
| 136... | payload |

The BIOS copies the payload to the load address, checks the sum, zeroes the rest of RAM as for a cartridge and
jumps to the entry address (version 2: relocate first, see v32DOS `docs/BOOT.md`). Any failed check is BOOT_NO_SECTOR,
and the next device in the order is tried. Partition types: 1 a DFS volume, 2 the v32dev mailbox (the card's last 16384
words, never to be written by a BIOS either), 3 a boot image area (below), 4 a v32nix volume (V32DOS's `docs/BOOT.md`; a BIOS neither reads nor writes it).

## DISK: (a host disk served by v32dev)

The fourth boot device, **DISK:**, is the first disk channel a v32dev host serves (the mailbox in the last 16384 words of the
memory card, see v32io's v32dev). The disk is read through the mailbox (READ requests, word-mode block channels only) and
must carry the same layout v4 header and boot sector as a card (`v32mem partition`, `v32mem sys`); the boot image is loaded
into scratch RAM (0x003E0000 up to the stack, 124,928 words of data) and started like a MEM: image. Both a disk and a card
may keep a large image in a **boot image area** (partition table type 3: 8 header words like the boot sector's, then the
payload) when the boot sector's own payload length is 0; the BIOS takes the first such area (table entry above word 4184
and inside the medium). A card is read where it is; a disk's header is read first and then the whole image. The BIOS waits up to 40 frames for a disk to appear. Failures show "no host disk (v32dev)" or the usual
"no boot sector / no boot image" messages. The boot menu entry is greyed out when no disk is served. The BIOS only reads
the mailbox, it never writes it: the status rows (POST "v32dev" line, SETUP Standard Features, Hardware Monitor, the
**v32dev Host Disks** page with per-channel disk size, layout, volumes and boot image) are all read-only.

## Booting V32DOS from MEM: or DISK: without a boot image

A medium that holds V32DOS volumes (partition type 1, or an unpartitioned card with the V32DF header) but **no boot
image** is not a failure when the BIOS carries a V32DOS kernel: `bios_boot_card` / `bios_boot_host` start the ROM kernel
instead of reporting BOOT_NO_IMAGE.

- **MEM:** the kernel starts as it does for the BIOS: boot device, and reads the card's own CONFIG.SYS / AUTOEXEC.BAT.
- **HDD sounds off:** the BIOS sets bit 30 (`BOOT_HINT_NOHDD`) in the same word when SETUP's Hard Drive Sounds is Disabled; V32DOS believes it only in a word that is a BIOS address.
- **DISK:** the BIOS sets bit 31 (`BOOT_HINT_DISK`) in the word it leaves at RAM[0x003FFFFF] (the ROM volume address is
  below 0x10100000, so the bit is free). The kernel then reads CONFIG.SYS from the ROM volume as if it held
  `DEVICE=V32DEV.SYS` and `BOOT=D:`: the driver brings the host disk up, the disk's own CONFIG.SYS, AUTOEXEC.BAT and
  COMMAND.COM run, and may load BYTEADDR.SYS / SPACESAVE.SYS and carry on to another volume (DISK2: ...). If the disk does
  not appear, "BOOT=D:: not available" is printed and the ROM volume's own boot goes on. The memory card (for the
  mailbox) must be inserted.

## ROM volume and embedded kernel

`romvol/` is packed into a V32DFS image (`tools/mkromvol.sh`) and emitted as
data inside `romvol_address()` (`inc/romvol.inc`). `boot_handoff()` stores that
address in RAM[0x003FFFFF] after clearing RAM and before jumping.
`tools/embedkernel.sh ../obj/V32DOS.asm [window]` links the V32DOS kernel into
the BIOS ROM after the BIOS window (default 393216 words); the volume header's
word 3 holds the kernel's address (the header is 8 words: `V32R`, version 2, the volume's words, the kernel, the TONE cell's start and loop end in the BIOS sound, the start of the HDD cells (the hard drive sounds) in it, one zero; the volume starts at word 8), so the `BIOS:` boot device jumps straight
to it. Without a kernel the entry is greyed out in the boot menu.

**`B:\EXAMPLES`.** `stageromvol.py` also puts the V32DOS project's `examples/*.BAS` in `B:\EXAMPLES\BAS\` and
`examples/*.ASM` in `B:\EXAMPLES\ASM\` (GORILLA, NIBBLES, SHAKEOUT, HELLO; about 13K words in the byte-packed volume), and copies
whatever is in `bios/romvol-extra/` to `B:` under the same path, so a file added there ships with the BIOS (only files you may
distribute). They are read where they are: `BASIC B:\EXAMPLES\BAS\GORILLA.BAS`, `ASM -o MEM:\H.COM B:\EXAMPLES\ASM\HELLO.ASM`.
`embedkernel.sh` stops the build when the BIOS code and the volume use over 90% of the window.

`tools/stageromvol.py` fills `romvol/` with the install set from the V32DOS build
(`obj/mod`, `src/fs.c`, `src/cmdtab.c`); run it after V32DOS's `mod/build.sh` and before
`mkromvol.sh`. The ROM volume is then ~268K words, so the BIOS window is 393216 words
(six 64K blocks; BIOS + volume use about 82% of it, and kernel + volume about 75% of the ROM). `mkromvol.sh` builds `v32mem` with `-DCARD_WORDS=786432`
(a ROM volume is not a card); the build order is: `mod/build.sh`, `Make.sh`, `stageromvol.py`,
`mkromvol.sh`, the BIOS `Make.sh`, `embedkernel.sh`.

`make` in the BIOS directory runs the whole chain (V32DOS mods and cart, `romvol`, the BIOS, `embed`);
`make plain` builds only the BIOS with the ROM volume already in `inc/romvol.inc`; `make DOS=/path`
points at the V32DOS project (default `..`), `make WINDOW=n` sets the window.
