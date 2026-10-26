#!/bin/sh
# tests/run.sh -- run the V32DOS cartridge headless in v32sim and compare what the screen shows with tests/golden/.
#
#   sh tests/run.sh [-u] [CART [BIOS]]   (BIOS = bin/V32BIOS.v32 checks the whole thing with V32BIOS)      -u: write the golden files instead of comparing
#
# CART defaults to bin/v32dos.v32, BIOS to $V32DOS_BIOS or StandardBios.v32 in the PATH (the toolchain has it).
# Needs v32sim, and v32mem (built by `make tools`). Each session in tests/sessionN.txt is typed on a v32kbd, a memory card
# prepared from tests/files/ is in the slot, and the screen is dumped after every command (tests/mkcmd.py: the script waits for
# the shell's prompt routine, not for a number of frames; `=TEXT` lines in a session are checks, a failed one fails the run).
# Sizes, the clock and the memory figures are masked (they change with every build), nothing else is.
cd "$(dirname "$0")/.."
UPDATE=0; [ "$1" = "-u" ] && { UPDATE=1; shift; }
CART=${1:-bin/v32dos.v32}
BIOS=${2:-${V32DOS_BIOS:-$(command -v StandardBios.v32)}}
[ -f "$CART" ] || { echo "no cartridge: $CART (make first)"; exit 2; }
[ -f "$BIOS" ] || { echo "no BIOS: set V32DOS_BIOS"; exit 2; }
command -v v32sim >/dev/null || { echo "v32sim not found"; exit 2; }
[ -x bin/v32mem ] || make tools >/dev/null || exit 2
W=${TMPDIR:-/tmp}/v32dos-test.$$; mkdir -p "$W"; trap 'rm -rf "$W"' EXIT
# the screens differ a little with the BIOS (the stock one and V32BIOS print different things), so each has its own golden files
G=tests/golden; case $(basename "$BIOS") in V32BIOS*) G=tests/golden-v32bios;; esac
fail=0
MAXFRAMES=${MAXFRAMES:-40000}
# the symbols (the shell's prompt routine is what the scripts wait for) and the C-line map of the cartridge, written by the build
SYM=${CART%.v32}.asm.sym; [ -f "$SYM" ] || SYM=obj/$(basename "${CART%.v32}").asm.sym
DBG=obj/$(basename "${CART%.v32}").vbin.debug
[ -f "$SYM" ] || { echo "no $SYM: the sessions wait for dos_print_prompt (make the cart first)"; exit 2; }
for sess in tests/session*.txt; do
    n=$(basename "$sess" .txt)
    bin/v32mem format "$W/card.memc" >/dev/null
    for f in tests/files/*; do bin/v32mem insert "$W/card.memc" "$f" "\\$(basename "$f")" >/dev/null; done
    python3 tests/mkcmd.py --file "$W/$n.cmd" "$sess"
    # v32sim in scripting mode: stdout is only the screen dumps, diagnostics go to stderr, and a failed check (`=TEXT` in the
    # session, or a wait for TEXT that never comes) is exit status 1; -x makes hitting the frame limit status 2
    timeout 600 v32sim -q --batch -x --max-frames=$MAXFRAMES -B "$BIOS" --fast -M "$W/card.memc" \
        --symbol-file="$SYM" --cart-c-debug="$DBG" "$CART" < "$W/$n.cmd" > "$W/$n.raw" 2> "$W/$n.err"
    st=$?
    sed -E -e 's/[0-9][0-9,]* (words|word\(s\)|byte\(s\)|bytes)/N \1/g' \
        -e 's/Current time is .*/Current time is TT/' -e 's/Current date is .*/Current date is DD/' \
        -e 's/^  (in use|free|allocatable at once) .*/  \1 N/' \
        -e 's/[0-9]+% full, now [0-9.]+:1/P% full, now R:1/' "$W/$n.raw" > "$W/$n.out"
    if [ $st -ne 0 ]; then
        echo "FAIL $n: v32sim exit status $st"; cat "$W/$n.err"; tail -5 "$W/$n.out"; fail=1; continue
    fi
    if [ $UPDATE = 1 ]; then
        mkdir -p $G; cp "$W/$n.out" "$G/$n.txt"; echo "wrote $G/$n.txt"
    elif diff -u "$G/$n.txt" "$W/$n.out" > "$W/$n.diff"; then
        echo "pass $n"
    else
        echo "FAIL $n"; head -40 "$W/$n.diff"; fail=1
    fi
done
exit $fail
