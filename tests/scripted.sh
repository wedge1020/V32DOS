#!/bin/sh
# tests/scripted.sh -- sessions written as v32sim commands (tests/scripts/NAME.cmd) for what tests/run.sh's typed sessions cannot do:
# single keys (kbd type "\e", kbd key f1) in a full-screen program (EDIT) and the colours of the screen (console --attrs).
#
#   sh tests/scripted.sh [-u] [CART [BIOS]]     -u writes the golden files (tests/golden-scripts, golden-scripts-v32bios for V32BIOS)
#
# Each script runs after this prologue (the shell is at its prompt, a v32kbd is on port 2):
#     break dos_print_prompt / kbd attach 2 / continue / run 30
# `break dos_print_prompt` + `continue` waits for the prompt again (a program that returns to it); `unbreak 0` before starting a program
# that does not (so `until "TEXT" timeout N` is what waits). The screen dumps (`console`, `console --attrs=all`) are the golden;
# tests/mask.sed masks sizes, the date and the clock as in tests/run.sh. Exit status 1: a check failed or a golden differs.
cd "$(dirname "$0")/.." || exit 2
. tools/cols.sh        # fit: status lines are cut to 80 columns (failure details are not)
UPDATE=; [ "$1" = "-u" ] && { UPDATE=1; shift; }
CART=${1:-bin/V32DOS.v32}
BIOS=${2:-$(sh tools/findbios.sh)}    # the stock BIOS: see tools/findbios.sh
[ -f "$CART" ] && [ -f "$BIOS" ] || { echo "scripted: need a cartridge and a BIOS (V32DOS_BIOS)"; exit 2; }
G=tests/golden-scripts; case $(basename "$BIOS") in V32BIOS*) G=tests/golden-scripts-v32bios;; esac
SYM=${CART%.v32}.asm.sym; [ -f "$SYM" ] || SYM=obj/$(basename "${CART%.v32}").asm.sym
DBG=obj/$(basename "${CART%.v32}").vbin.debug
[ -f "$SYM" ] || { echo "scripted: no $SYM (make the cart first)"; exit 2; }
W=$(mktemp -d "${TMPDIR:-/tmp}/v32dos-scripted.XXXXXX"); trap 'rm -rf "$W"' EXIT
fail=0; ran=0
for s in tests/scripts/*.cmd; do
    [ -f "$s" ] || continue
    n=$(basename "$s" .cmd); ran=$((ran + 1))
    sh tests/mkcard.sh "$W/card.memc" >/dev/null || { fit "FAIL $n: no card"; fail=1; continue; }
    { echo "break dos_print_prompt"; echo "kbd attach 2"; echo "continue"; echo "run 30"; cat "$s"; echo "quit"; } > "$W/$n.cmd"
    timeout "${TIMEOUT:-600}" v32sim -q --batch -x --max-frames="${MAXFRAMES:-60000}" -B "$BIOS" --fast -M "$W/card.memc" \
        --symbol-file="$SYM" --cart-c-debug="$DBG" "$CART" < "$W/$n.cmd" > "$W/$n.raw" 2> "$W/$n.err"
    st=$?
    sed -E -f tests/mask.sed "$W/$n.raw" > "$W/$n.out"
    if [ $st -ne 0 ]; then fit "FAIL $n: v32sim exit status $st"; head -5 "$W/$n.err"; tail -5 "$W/$n.out"; fail=1; continue; fi
    if [ -n "$UPDATE" ]; then mkdir -p "$G"; cp "$W/$n.out" "$G/$n.txt"; fit "wrote $G/$n.txt"
    elif [ ! -f "$G/$n.txt" ]; then fit "FAIL $n: no golden file (run with -u)"; echo "      $G/$n.txt"; fail=1
    elif diff -u "$G/$n.txt" "$W/$n.out" > "$W/$n.diff"; then fit "pass $n"
    else fit "FAIL $n"; head -30 "$W/$n.diff"; fail=1; fi
done
[ $ran -gt 0 ] || { echo "scripted: no tests/scripts/*.cmd"; exit 2; }
exit $fail
