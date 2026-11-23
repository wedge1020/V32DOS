#!/bin/sh
# tests/fragsim.sh -- DEFRAG on cards scattered by bin/v32frag, end to end in v32sim (no goldens: it checks what DEFRAG says and
# that every file is still the same afterwards, with v32frag --compare).
#
#   sh tests/fragsim.sh [CART [BIOS]]        (after `. tools/env.sh` and `make full`; BIOS as in tests/run.sh)
#
# Card 1: plain, word-addressed: tests/files/* and some sources, a third of them deleted, then scattered (seed 3).
# Card 2: partitioned, MEM: 64K words, MEM2: the rest byte-addressed; both scattered. BYTEADDR ON first, then DEFRAG on both.
# Card 3: compressed MEM2: (words inside) and MEM3: (bytes inside), scattered, one file deleted: DEFRAG gathers them and clears
#         the free space (a C compiler builds the helper tests/mkss.c).
# The screens are left in $W (WORKDIR, default a temp directory) for a look: card1.out, card2.out, card3.out.
cd "$(dirname "$0")/.." || exit 2
. tools/cols.sh        # fit: status lines are cut to 80 columns (failure details are not)
CART=${1:-bin/V32DOS.v32}
BIOS=${2:-$(sh tools/findbios.sh)}    # the stock BIOS: see tools/findbios.sh
SIM=${V32SIM:-$(command -v v32sim)}
W=${WORKDIR:-${TMPDIR:-/tmp}/v32dos-fragsim.$$}
SYM=${CART%.v32}.asm.sym; [ -f "$SYM" ] || SYM=obj/$(basename "${CART%.v32}").asm.sym
HERE=$(sh tools/simtools.sh)    # v32sim's tools/ (v32sim-session.py): see tools/simtools.sh
miss=
[ -f "$CART" ] || miss="$miss
  the cart $CART (make full)"
[ -n "$BIOS" ] && [ -f "$BIOS" ] || miss="$miss
  a BIOS (pass it as the second argument, or set V32DOS_BIOS: tools/findbios.sh found none)"
[ -n "$SIM" ] && [ -x "$SIM" ] || miss="$miss
  v32sim (not in the PATH: . tools/env.sh, or set V32SIM)"
[ -n "$HERE" ] || miss="$miss
  v32sim's tools/v32sim-session.py (not found where tools/simtools.sh looks: set V32SIM_HOME to a v32sim checkout)"
[ -f "$SYM" ] || miss="$miss
  the symbol file $SYM (make the cart first)"
[ -z "$miss" ] || { echo "fragsim: missing:$miss"; exit 2; }
[ -x bin/v32frag ] && [ -x bin/v32mem ] || make tools >/dev/null || exit 2
mkdir -p "$W" || exit 2
TMO=; command -v timeout >/dev/null 2>&1 && TMO="timeout 900"
fail=0
ok()  { fit "ok:   $*"; }
bad() { fit "FAIL: $*"; fail=1; }

fill() {    # fill IMAGE PART FILES...: insert, then delete every third
    img=$1 p=$2; shift 2
    n=0
    for f in "$@"; do n=$((n + 1)); bin/v32mem insert "$img" -p "$p" -b "$f" "\\F$n.DAT" >/dev/null 2>&1 || break; done
    k=3; while [ $k -le $n ]; do bin/v32mem delete "$img" -p "$p" "\\F$k.DAT" >/dev/null 2>&1; k=$((k + 3)); done
}

run() {     # run NAME: type $W/NAME.txt with the card $W/NAME.memc
    python3 -I "$HERE/v32sim-session.py" --prompt-symbol dos_print_prompt --file "$W/$1.cmd" "$W/$1.txt" || return 1
    $TMO "$SIM" -q --batch -x --max-frames=400000 -B "$BIOS" --fast -M "$W/$1.memc" --symbol-file="$SYM" \
        "$CART" <"$W/$1.cmd" >"$W/$1.out" 2>"$W/$1.err"
}

# ---- card 1 ----
bin/v32mem format "$W/card1.memc" >/dev/null
fill "$W/card1.memc" 1 tests/files/* docs/*.md
bin/v32frag --seed 3 --no-backup "$W/card1.memc" >"$W/card1.frag" || { bad "v32frag card 1"; cat "$W/card1.frag"; }
cp "$W/card1.memc" "$W/card1.before"
cat >"$W/card1.txt" <<'EOF'
defrag /a /q
chkdsk
{Any key: leave}defrag /a
~x
defrag /q
defrag /a /q
chkdsk
EOF
if run card1; then
    grep -q "scattered [1-9][0-9]*% -> 0%" "$W/card1.out" && ok "card 1: DEFRAG /Q gathered the files (scattered N% -> 0%)" ||
        bad "card 1: DEFRAG /Q did not end at 0%"
    grep -Eq "Stopped|failed|No gap is big enough" "$W/card1.out" && bad "card 1: DEFRAG reported a problem"
    bin/v32frag --compare "$W/card1.before" "$W/card1.memc" >"$W/card1.cmp" && ok "card 1: $(cat "$W/card1.cmp")" ||
        { bad "card 1: files changed"; cat "$W/card1.cmp"; }
    bin/v32frag -n "$W/card1.memc" | grep -q "1 gap(s).*scattered 0%" && ok "card 1: v32frag agrees: one gap" ||
        bad "card 1: v32frag sees gaps after DEFRAG"
else
    bad "card 1: the session failed"; cat "$W/card1.err"; tail -20 "$W/card1.out"
fi

# ---- card 2 ----
bin/v32mem format "$W/card2.memc" >/dev/null
bin/v32mem partition "$W/card2.memc" 64K,*B >/dev/null
fill "$W/card2.memc" 1 tests/files/* docs/B*.md docs/C*.md
fill "$W/card2.memc" 2 tests/files/* docs/*.md src/*.c
bin/v32frag -p all --seed 5 --no-backup "$W/card2.memc" >"$W/card2.frag" || { bad "v32frag card 2"; cat "$W/card2.frag"; }
cp "$W/card2.memc" "$W/card2.before"
cat >"$W/card2.txt" <<'EOF'
byteaddr on
defrag mem2: /a /q
defrag mem2: /q
defrag mem: /q
chkdsk mem2:
defrag mem: /a /q
defrag mem2: /a /q
EOF
if run card2; then
    c=$(grep "moved .*scattered [1-9][0-9]*% -> 0%" "$W/card2.out" | sed 's/ *$//' | sort -u | wc -l | tr -d ' ')
    [ "$c" -eq 2 ] && ok "card 2: DEFRAG /Q gathered MEM: and MEM2:" || bad "card 2: $c of 2 volumes ended at 0%"
    bin/v32frag --compare "$W/card2.before" "$W/card2.memc" >"$W/card2.cmp" && ok "card 2: $(cat "$W/card2.cmp")" ||
        { bad "card 2: files changed"; cat "$W/card2.cmp"; }
else
    bad "card 2: the session failed"; cat "$W/card2.err"; tail -20 "$W/card2.out"
fi

# ---- card 3: compressed volumes (SPACESAVE): MEM2: word-addressed inside, MEM3: byte-addressed inside ----
${CC:-cc} -O2 -o "$W/mkss" tests/mkss.c || exit 2
bin/v32mem format "$W/card3.memc" >/dev/null
bin/v32mem partition "$W/card3.memc" 32K,96K,* >/dev/null
"$W/mkss" "$W/card3.memc" 2 >/dev/null && "$W/mkss" "$W/card3.memc" 3 --byteaddr >/dev/null
fill "$W/card3.memc" 2 tests/files/* docs/*.md
fill "$W/card3.memc" 3 tests/files/* docs/*.md src/*.c
bin/v32frag -p all --seed 9 --no-backup "$W/card3.memc" >"$W/card3.frag" || { bad "v32frag card 3"; cat "$W/card3.frag"; }
bin/v32mem delete "$W/card3.memc" -p 3 '\F2.DAT' >/dev/null 2>&1     # its data stays in the free space: DEFRAG clears it
cp "$W/card3.memc" "$W/card3.before"
cat >"$W/card3.txt" <<'EOF'
spacesave on
byteaddr on
spacesave
{ENTER Defragment}defrag mem2:
{Working...}~d
@run 40
@hold esc 12
@run 20
=file(s) moved so far. Nothing is lost.
~q
defrag mem2: /q
defrag mem3: /q
spacesave
chkdsk mem2:
chkdsk mem3:
{Any key: leave}defrag mem3: /a
~x
EOF
if run card3; then
    c=$(grep "moved .*scattered [1-9][0-9]*% -> 0%" "$W/card3.out" | sed 's/ *$//' | sort -u | wc -l | tr -d ' ')
    [ "$c" -eq 2 ] && ok "card 3: DEFRAG /Q gathered the compressed MEM2: and MEM3:" || bad "card 3: $c of 2 compressed volumes ended at 0%"
    grep -Eq "^ *[1-9][0-9,]* bytes of old data cleared" "$W/card3.out" && ok "card 3: the deleted file's data was cleared from MEM3:" ||
        bad "card 3: no old data cleared on MEM3:"
    [ "$(grep -c "No problems found" "$W/card3.out")" -ge 2 ] || bad "card 3: CHKDSK found problems"
    bin/v32frag --compare "$W/card3.before" "$W/card3.memc" >"$W/card3.cmp" && ok "card 3: $(cat "$W/card3.cmp")" ||
        { bad "card 3: files changed"; cat "$W/card3.cmp"; }
else
    bad "card 3: the session failed"; cat "$W/card3.err"; tail -20 "$W/card3.out"
fi

[ $fail -eq 0 ] && fit "fragsim.sh: all passed" || fit "fragsim.sh: failures"
echo "  the screens are in $W"
exit $fail
