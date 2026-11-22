# Tests

Headless checks with `v32shot` / `v32peek` of v32sim (screenshots as `.ppm`).

    cd tests
    v32shot ../bin/V32BIOS.v32 carts/snake.v32 scripts/setup.script /tmp/s 140 175
    v32peek ../bin/V32BIOS.v32 carts/frames.v32 scripts/boot.script 500 4190208 4096

`tools/kbdscript.py "20:+LCTRL 22:+s 24:-s 26:-LCTRL"` writes a script of v32kbd events (frame:+KEY / frame:-KEY).

| script | does |
|--------|------|
| boot | nothing: POST, then boot |
| f8 | F8 at frame 40: the boot menu |
| setup | CTRL+S, ESC (skip the memory test), then through SETUP |

| cart | purpose |
|------|---------|
| snake.v32 | a real cartridge that boots |
| frames.c | draws every frame; after the hand-over RAM is zero except the cartridge's own words and BOOTINFO words 0 and 1 |
| divz.c | division by zero: the error screen |
| trapvec.c | the fault vector: arms `TRAP_VECTOR` and `TRAP_KEY`, divides by zero, the handler runs and the program goes on (`hit` 1, `code` 6, `cap` 0x4E495807, `after` 1) |
| trapdeep.c | never arms it, but a 100-word local leaves junk in the cells and then it divides by zero: the error screen, as ever |

`sh trapvec.sh [V32BIOS.v32]` builds these carts and checks all of it headless (BOOTINFO words 0 and 1 too).
`sh settings.sh [V32BIOS.v32]` saves in SETUP twice and checks that settings it does not know (32..34) survive.

Other checks: `python3 tools/check_regions.py` (texture regions), `-DMEMTEST_FAULT_AT` build (failure path),
building with `TEST_NO_CART` defined in `inc/config.h` (the "No bootable device" screen).

## The memory card (layout v4)

A card made with v32DOS's `v32mem` (`v32mem format c.memc; v32mem partition c.memc 2; v32mem sys c.memc BOOTDEMO.SYS`)
tests both card features. `V32PEEK_CARD=c.memc v32peek ... ` and `V32SHOT_CARD=c.memc v32shot ...` give the BIOS the card.

* **Boot from MEM:**  F8, ESC (skip the memory test), then DOWN + ENTER in the boot menu with a cartridge present; or build
  with `TEST_NO_CART` and it boots by itself. `BOOTDEMO.SYS` halts at ip 0x1005 after writing `45063 42 114 30 25` at
  RAM 0x200000 (`v32peek ... 0x200000 5`).
* **Failure screens** (build with `TEST_NO_CART`): a card with the boot image's checksum word (card word 93) changed
  says "boot image is damaged"; a partitioned card without `sys`: "no boot image"; a plain formatted card: "no boot sector".
* **Settings:** CTRL+S, ESC, F6 (failsafe defaults), Y, F10, Y writes the block (card words 24-87: `V32C`, 1, 16, the 16
  values, zeros, a checksum); a later boot with that card shows the failsafe boot order and boot delay on the POST screen.

## Host disk boot (tests/hostdisk.py)

`V32DEV_PY=/path/to/v32dev.py python3 tests/hostdisk.py` (skipped when unset; needs v32mem and v32sim on PATH, v32mod for
the second case). Two runs: a card with a v32dev mailbox and a partitioned disk image whose boot image is BOOTDEMO.SYS
(in the boot sector), then one whose image is `examples/bigboot.c` (6092 words, in a boot image area, `v32mem partition
IMAGE 64K,@16K,*`). Each is served, then F8 / ESC / DOWN x3 / ENTER in v32sim boots DISK: and RAM at 0x200000 is checked
(45063 42 114 30 25, and 45063 348750 6000). `KEEP=1` keeps the screenshots.
