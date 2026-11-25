#!/bin/sh
# tests/mkcard-rom.sh CARD.memc -- like mkcard.sh, but a partitioned card whose settings block (the BIOS's CMOS, card words 24-87)
# puts MEM: first in the boot order: with the cartridge in, V32BIOS then runs the V32DOS kernel in its own ROM from the card,
# not the cartridge's, and C: is the data volume at the end of the cartridge (src/fs.c dfs_mount_cartrom).
cd "$(dirname "$0")/.." || exit 2
[ -x bin/v32mem ] || make tools >/dev/null || exit 2
bin/v32mem format "$1" >/dev/null || exit 1
bin/v32mem partition "$1" 1 >/dev/null || exit 1
for f in tests/files/*; do bin/v32mem insert "$1" "$f" "\\$(basename "$f")" >/dev/null || exit 1; done
python3 - "$1" <<'PY'
import struct, sys
p = sys.argv[1]
d = bytearray(open(p, "rb").read())
# settings: time 0, date 0, quick post 1, memtest off 2, boot delay 0, boot1 MEM (2), boot2 CART (1), boot3 BIOS (3), v32io keyboard on (1), gamepad 3 = port 2 (2)
v = [0, 0, 1, 2, 0, 2, 1, 3, 1, 2]
blk = [0x43323356, 1, len(v)] + v
blk += [0] * (63 - len(blk))
blk.append(sum(blk[1:63]) & 0xFFFFFFFF)
struct.pack_into("<64I", d, 8 + 4 * 24, *blk)
open(p, "wb").write(d)
PY
