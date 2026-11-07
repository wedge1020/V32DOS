#!/bin/sh
# tests/nixpart.sh -- v32mem and the v32nix partition (type 4; docs/PROPOSAL-V32NIX.md VN-1), without the emulator.
#   sh tests/nixpart.sh      (needs bin/v32mem: make tools; exit status 0: all passed, 1: a check failed)
# `%SIZE` in `v32mem partition` makes a type-4 entry: listed by `parts`, never given a V32DFS header, left blank, and the V32DFS volumes
# around it work (-p N counts the type-1 volumes only, as MEM:, MEM2: ... do).
cd "$(dirname "$0")/.." || exit 2
[ -x bin/v32mem ] || make tools >/dev/null || exit 2
M=$PWD/bin/v32mem
W=$(mktemp -d "${TMPDIR:-/tmp}/nixpart.XXXXXX"); trap 'rm -rf "$W"' EXIT
C=$W/c.memc; bad=0
check() { if [ "$2" = "$3" ]; then echo "pass $1"; else echo "FAIL $1: wanted '$3', got '$2'"; bad=1; fi; }
fails() { if "$@" >/dev/null 2>&1; then return 1; else return 0; fi; }
types() { $M parts "$C" | sed -n 's/^  table entry [0-9]*: type \([0-9]*\),.*/\1/p' | tr '\n' ' '; }

$M format "$C" >/dev/null
$M partition "$C" '64K,%32K,*' >/dev/null
check "64K,%32K,*: the table is 1 4 1 2"        "$(types)" "1 4 1 2 "
check "parts calls type 4 a v32nix volume"       "$($M parts "$C" | grep -c '(v32nix volume)')" "1"
# the entry: first word, length
check "the v32nix entry is 32768 words"          "$($M parts "$C" | sed -n 's/.*type 4, words [0-9]*\.\.[0-9]* (\([0-9]*\) words).*/\1/p')" "32768"
# the volumes around it work; -p 1 and -p 2 are the type-1 volumes (MEM: and MEM2:)
echo hello > "$W/h.txt"
$M insert "$C" "$W/h.txt" '\ONE.TXT'  >/dev/null
$M insert "$C" "$W/h.txt" '\TWO.TXT' -p 2 >/dev/null
check "MEM: holds ONE.TXT"                       "$($M list "$C" | grep -c ONE.TXT)" "1"
check "MEM2: holds TWO.TXT, not ONE.TXT"         "$($M list "$C" -p 2 | grep -c 'TWO.TXT')" "1"
check "there is no third volume"                 "$(fails $M list "$C" -p 3 && echo refused)" "refused"
# the v32nix volume stays all zero (no V32DFS header was put in it)
START=$($M parts "$C" | sed -n 's/.*type 4, words \([0-9]*\)\.\..*/\1/p')
check "the v32nix volume is blank"               "$(od -An -v -tu4 -j $((START*4)) -N $((32768*4)) "$C" | tr -d ' \n0')" ""
# layouts
$M partition "$C" '%*' >/dev/null;           check "%*: one v32nix volume alone"        "$(types)" "4 2 "
$M partition "$C" '%*,%*' >/dev/null;        check "%*,%*: two, equal shares"           "$(types)" "4 4 2 "
$M partition "$C" '64K,@32K,%32K,*' >/dev/null; check "volume, boot area, v32nix, volume"  "$(types)" "1 3 4 1 2 "
check "%SIZE takes no B or W"                    "$(fails $M partition "$C" '64K,%32KB' && echo refused)" "refused"
check "a v32nix volume under 16K is refused"     "$(fails $M partition "$C" '64K,%8K' && echo refused)" "refused"
check "sizes that do not fit are refused"        "$(fails $M partition "$C" '%200K,%200K' && echo refused)" "refused"
# a re-layout leaves nothing of an old v32nix super block behind
nixat() { $M parts "$C" | sed -n 's/.*type 4, words \([0-9]*\)\.\..*/\1/p'; }
nixwords() { od -An -v -tu4 -j $(( $(nixat) * 4 )) -N 4096 "$C" | tr -d ' \n0'; }
$M partition "$C" '%64K' >/dev/null
printf 'xxxx' | dd of="$C" bs=4 seek=$(( $(nixat) + 3 )) conv=notrunc 2>/dev/null
check "(the test poisoned the volume first)"     "$([ -n "$(nixwords)" ] && echo yes)" "yes"
$M partition "$C" '%64K' >/dev/null
check "re-laying out blanks the v32nix volume"   "$(nixwords)" ""
exit $bad
