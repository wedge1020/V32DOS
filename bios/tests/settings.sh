#!/bin/sh
# bios/tests/settings.sh [BIOS] -- SETUP's Save keeps the settings it does not know (docs/BOOT.md "The settings block"): a card whose
# settings block holds 35 settings (32..34 as v32nix's S_NIX_ROOT, S_NIX_HOME, S_NIX_FAULT would be: added on the host to the block
# a first Save wrote) is booted with V32BIOS, SETUP is entered (CTRL+S, ESC past the memory test) and left with F10 + Y (Save). Afterwards the block must still say
# n = 35, words 32..34 must be what they were, and the checksum must hold. Needs v32sim and bin/v32mem (make full). Exit 0 passed,
# 1 failed, 77 skipped.
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$HERE/../..
. "$ROOT/tools/cols.sh"        # fit: status lines are cut to 80 columns (failure details are not)
BIOS=${1:-$ROOT/bin/V32BIOS.v32}
command -v v32sim >/dev/null || { fit "skip settings: no v32sim (. tools/env.sh)"; exit 77; }
command -v python3 >/dev/null || { fit "skip settings: no python3"; exit 77; }
[ -f "$BIOS" ] && [ -x "$ROOT/bin/v32mem" ] || { echo "settings: need $BIOS and bin/v32mem (make full)"; exit 2; }
W=$(mktemp -d "${TMPDIR:-/tmp}/settings.XXXXXX"); trap 'rm -rf "$W"' EXIT
"$ROOT/bin/v32mem" format "$W/card.memc" >/dev/null && "$ROOT/bin/v32mem" partition "$W/card.memc" '*' >/dev/null || exit 2

# write / check the settings block (card words 24..87; the image has the 8-byte V32-MEMC header)
cat >"$W/blk.py" <<'EOF'
import struct, sys
p, mode = sys.argv[1], sys.argv[2]
b = bytearray(open(p, 'rb').read()); at = 8 + 24 * 4
def w(i): return struct.unpack_from('<I', b, at + 4 * i)[0]
def put(i, v): struct.pack_into('<I', b, at + 4 * i, v & 0xFFFFFFFF)
if mode == 'write':          # onto the block a first Save wrote (this BIOS's 18 settings, as SETUP left them)
    assert w(0) == 0x43323356 and w(2) == 18, 'the first Save did not write the block'
    put(2, 35); put(3 + 32, 111); put(3 + 33, 222); put(3 + 34, 333)
    put(63, sum(w(i) for i in range(1, 63)))
    open(p, 'wb').write(b)
else:
    ok = sum(w(i) for i in range(1, 63)) & 0xFFFFFFFF == w(63)
    print(w(0) == 0x43323356, w(2), w(3 + 32), w(3 + 33), w(3 + 34), ok)
EOF
cat >"$W/cmd" <<'EOF'
kbd attach 2
run 20
kbd key ctrl+s
run 20
kbd key esc
run 240
kbd key f10
run 30
kbd key y
run 120
quit
EOF
CART=$HERE/carts/snake.v32
# a first Save writes this BIOS's own block (n = 18); then settings 32..34 are added on the host, and a second Save must keep them
v32sim -q --batch -x --fast -B "$BIOS" -M "$W/card.memc" "$CART" <"$W/cmd" >"$W/out1" 2>&1
python3 -I "$W/blk.py" "$W/card.memc" write || { fit "FAIL settings: the first Save wrote no block"; exit 1; }
v32sim -q --batch -x --fast -B "$BIOS" -M "$W/card.memc" "$CART" <"$W/cmd" >"$W/out" 2>&1
got=$(python3 -I "$W/blk.py" "$W/card.memc" check)
if [ "$got" = "True 35 111 222 333 True" ]; then fit "pass settings: SETUP's Save kept settings 32..34 (n = 35)"; exit 0; fi
fit "FAIL settings: SETUP's Save lost settings 32..34"
echo "      wanted 'True 35 111 222 333 True', got '$got'"
exit 1
