#!/bin/sh
# bios/tests/trapvec.sh [BIOS] -- checks the fault vector (docs/BOOT.md "The fault vector") on V32BIOS, headless with v32peek.
#
#   sh bios/tests/trapvec.sh                  # bin/V32BIOS.v32 of the project, after `make full`
#   sh bios/tests/trapvec.sh path/V32BIOS.v32
#
# trapvec.c arms the vector and divides by zero: the handler must run once with code 6 and the program must go on at the address the
# handler returned (globals hit 1, code 6, cap 0x4E495807, after 1). divz.c never arms it: the error screen, R0..R3 saved, the cells
# untouched. trapdeep.c never arms it either but leaves junk in the cells with a deep stack: the error screen all the same. Needs v32cc, v32as, packrom and v32peek on the PATH (. tools/env.sh). Exit status 0: all passed, 1: a check failed,
# 77: skipped (no tool chain).
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/../../tools/cols.sh"        # fit: status lines are cut to 80 columns (failure details are not)
BIOS=${1:-$HERE/../../bin/V32BIOS.v32}
for t in v32cc v32as packrom v32peek; do command -v $t >/dev/null || { fit "skip trapvec: no $t (. tools/env.sh)"; exit 77; }; done
[ -f "$BIOS" ] || { echo "no BIOS: $BIOS (make full)"; exit 2; }
BIOS=$(cd "$(dirname "$BIOS")" && pwd)/$(basename "$BIOS")
W=$(mktemp -d "${TMPDIR:-/tmp}/trapvec.XXXXXX"); trap 'rm -rf "$W"' EXIT
cp "$HERE/carts/build.sh" "$HERE/carts/trapvec.c" "$HERE/carts/divz.c" "$W/"
cd "$W" || exit 2
bad=0
cp "$HERE/carts/trapdeep.c" "$W/"
for c in trapvec divz trapdeep; do sh build.sh $c >/dev/null 2>&1 || { fit "FAIL: $c does not build"; exit 1; }; done
# peek NAME ADDRESS COUNT -> the words, one line, blanks only between them
peek() { v32peek "$BIOS" "$1.v32" "$HERE/scripts/boot.script" 700 "$2" "$3" | sed -n '3p' | sed 's/^[ 0-9]*: *//'; }
# state NAME -> "running" / "halted" and whether ip is in the BIOS ROM (0x1...): the error screen is the BIOS running its own code
state() { v32peek "$BIOS" "$1.v32" "$HERE/scripts/boot.script" 700 1 1 | sed -n '1s/^frames=[0-9]* \([a-z]*\) ip=0x\(.\).*/\1 \2/p'; }
check() { if [ "$2" = "$3" ]; then fit "pass $1"; else fit "FAIL $1"; echo "      wanted '$3', got '$2'"; bad=1; fi; }
# the globals are at RAM 1..5: zero hit code cap after
check "trapvec: hit 1, code 6, cap 0x4E495807, after 1" "$(peek trapvec 1 5)" "0 1 6 1313429511 1"
check "trapvec: TRAP_VECTOR was cleared"                "$(peek trapvec $((0x3FFFEE)) 1)" "0"
check "divz (no vector): the handler never ran"        "$(peek divz 1 5)" "0 0 0 0 0"
check "divz (no vector): the cells are untouched"      "$(peek divz $((0x3FFFED)) 3)" "0 0 0"
check "divz (no vector): R0 = error code 6 saved"      "$(peek divz $((0x3FFFF0)) 1)" "6"
check "BOOTINFO word 0 as a cartridge finds it"        "$(peek divz $((0x3FFFC0)) 1)" "1313429511"
check "BOOTINFO word 1: booted from CART (DEV_CART 1)"  "$(peek divz $((0x3FFFC1)) 1)" "1"
check "trapvec: the key was cleared too"                "$(peek trapvec $((0x3FFFEC)) 1)" "0"
check "trapdeep (junk in the cells): R0 = code 6 saved" "$(peek trapdeep $((0x3FFFF0)) 1)" "6"
check "trapdeep (junk in the cells): the error screen"  "$(state trapdeep)" "running 1"
check "divz: the error screen is the BIOS running"      "$(state divz)" "running 1"
exit $bad
