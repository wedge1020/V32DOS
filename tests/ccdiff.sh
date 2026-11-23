#!/bin/sh
# tests/ccdiff.sh -- the differential test of CC (docs/CC.md): the same C file through CC on the console (v32sim, the
# cartridge's C:\CC\CC.COM and C:\DOS\ASM.COM) and through the host tools (bin/v32mod: v32cc + v32as + pack); the two
# module files must be the same, byte for byte.
#
#   sh tests/ccdiff.sh [CART [BIOS]]         (after make; needs . tools/env.sh)
#
# One PASS/FAIL line per program, exit status 1 on any failure. The programs: V32DOS's own hello, ver, cls, echo, find
# and dir (mod/*.c), tests/reloc.c (pointer tables, function pointers, a switch, string literals, static data),
# examples/api.c and examples/libtest.c (the C library headers of C:\INC, which are mod/inc/ on the host).
cd "$(dirname "$0")/.." || exit 2
. tools/cols.sh        # fit: status lines are cut to 80 columns (failure details are not)
CART=${1:-bin/V32DOS.v32}
BIOS=${2:-$(sh tools/findbios.sh)}    # the stock BIOS: see tools/findbios.sh
SYM=obj/V32DOS.asm.sym
[ -n "$BIOS" ] && [ -f "$BIOS" ] || { echo "no BIOS: set V32DOS_BIOS (tools/findbios.sh lists where it looks)"; exit 2; }
TOOLS=$(sh tools/simtools.sh) || { echo "v32sim's tools not found (see tools/simtools.sh)"; exit 2; }
W=${TMPDIR:-/tmp}/ccdiff.$$; mkdir -p "$W/host"
trap 'rm -rf "$W"' EXIT
PROGS="mod/hello.c mod/ver.c mod/cls.c mod/echo.c mod/find.c mod/dir.c tests/reloc.c examples/api.c examples/libtest.c"
[ -x bin/v32mod ] || ${CC:-cc} -O2 -o bin/v32mod tools/v32mod.c || exit 2
[ -x bin/v32mem ] || make tools >/dev/null || exit 2
bin/v32mem format "$W/card.memc" >/dev/null || exit 2
{ echo "mem:"; } > "$W/session.txt"
for p in $PROGS; do
    n=$(basename "$p" .c | tr a-z A-Z)
    bin/v32mem insert "$W/card.memc" "$p" "\\$n.C" >/dev/null || exit 2
    bin/v32mod -p -I mod -I mod/inc -w "$W/host/$n.work" -o "$W/host/$n.COM" "$p" >/dev/null || { fit "FAIL $n: the host build failed"; exit 1; }
    echo "cc $n.c" >> "$W/session.txt"
done
python3 -I "$TOOLS/v32sim-session.py" --prompt-symbol dos_print_prompt --file "$W/s.cmd" "$W/session.txt" || exit 2
v32sim -q --batch -x --max-frames=60000 -B "$BIOS" --fast -M "$W/card.memc" --symbol-file="$SYM" "$CART" < "$W/s.cmd" > "$W/screen.txt" 2> "$W/err.txt"
[ $? -eq 0 ] || { echo "FAIL: v32sim (see the screen below)"; tail -20 "$W/screen.txt"; exit 1; }
fail=0
for p in $PROGS; do
    n=$(basename "$p" .c | tr a-z A-Z)
    if bin/v32mem extract "$W/card.memc" "\\$n.COM" "$W/$n.COM" >/dev/null 2>&1 && cmp -s "$W/$n.COM" "$W/host/$n.COM"; then
        fit "PASS $n ($(wc -c < "$W/$n.COM" | tr -d ' ') bytes, same as the host's)"
    else
        fit "FAIL $n: CC and the host tools differ (or CC wrote nothing)"; fail=1
    fi
done
exit $fail
