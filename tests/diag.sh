#!/bin/sh
# tests/diag.sh -- replay a session and look around afterwards (v32sim: bt, locals, stats, the screen).
#
#   sh tests/diag.sh N [CART [BIOS]]         session N of tests/ (N, 4 or session04: tests/session04.txt), default cart bin/V32DOS.v32
#
# tests/run.sh stops a session at its first failed check and shows the screen; this runs the same typed session in v32sim
# WITHOUT --batch (a failed `expect` or an `until` that times out is reported and the session goes on), then asks v32sim for the
# call stack, the locals of the innermost frame with C-line information, the GPU/SPU/bus counters (`stats`) and the screen.
# Output is on stdout; `V32DIAG_CMDS='cmd;cmd'` adds your own commands before the report (e.g. `break V32DOS.c:1200`; the
# optimized cart has labels but no C-line map: use symbols, `print dos_cwd`, `x NAME`).
cd "$(dirname "$0")/.."
N=${1:?usage: tests/diag.sh N [CART [BIOS]]}
CART=${2:-bin/V32DOS.v32}
BIOS=${3:-$(sh tools/findbios.sh)}    # the stock BIOS: see tools/findbios.sh
. tests/sessname.sh
SESS=tests/$(sessname "$N").txt
[ -f "$SESS" ] && [ -f "$CART" ] && [ -f "$BIOS" ] || { echo "diag: need $SESS, $CART and a BIOS (V32DOS_BIOS)"; exit 2; }
HOME_=$(sh tools/simtools.sh)/..    # v32sim's tools/: see tools/simtools.sh
SYM=${CART%.v32}.asm.sym; [ -f "$SYM" ] || SYM=obj/$(basename "${CART%.v32}").asm.sym
DBG=obj/$(basename "${CART%.v32}").vbin.debug
W=$(mktemp -d "${TMPDIR:-/tmp}/v32dos-diag.XXXXXX"); trap 'rm -rf "$W"' EXIT
python3 -I "$HOME_/tools/v32sim-session.py" --prompt-symbol dos_print_prompt --file "$W/s.cmd" "$SESS" || exit 2
sh tests/mkcard.sh "$W/card.memc" >/dev/null || exit 2
{
    grep -v '^quit' "$W/s.cmd"
    echo "print 0xD1A6"
    [ -n "${V32DIAG_CMDS:-}" ] && echo "$V32DIAG_CMDS" | tr ';' '\n'
    echo "bt"; echo "locals"; echo "stats"; echo "console"
} > "$W/full.cmd"
v32sim --fast -B "$BIOS" -M "$W/card.memc" --symbol-file="$SYM" --cart-c-debug="$DBG" --max-frames="${MAXFRAMES:-40000}" "$CART" < "$W/full.cmd" 2>&1 |
    awk '/0xD1A6/ {on=1} on || /FAILED|timed out|did not/ {print}' | head -n "${V32DIAG_LINES:-100}"
