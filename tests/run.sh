#!/bin/sh
# tests/run.sh -- run the V32DOS cartridge headless in v32sim and compare what the screen shows with tests/golden/.
#
#   sh tests/run.sh [-u] [SESSION...] [CART [BIOS]]   (BIOS = bin/V32BIOS.v32 checks the whole thing with V32BIOS)      -u: write the golden files instead of comparing
#   SESSION: 4, 04 or session04 (or SESSIONS="4 8" in the environment) runs only those sessions (with -u it writes only their goldens)
#
# A thin wrapper: the work is v32sim's tools/v32sim-golden.sh (V32SIM_HOME = a v32sim checkout, or v32sim and its tools/ next
# to each other on the PATH; V32SIM overrides the binary). Each session in tests/sessionNN.txt is typed on a v32kbd
# (syntax: v32sim tools/v32sim-session.py), the memory card comes from tests/mkcard.sh, the screen is dumped after every command
# and compared with tests/golden/ (tests/golden-v32bios/ when the BIOS is V32BIOS). tests/mask.sed masks sizes, the clock and
# the memory figures; nothing else is masked.
# CART defaults to bin/V32DOS.v32, BIOS to the stock BIOS tools/findbios.sh finds ($V32DOS_BIOS, the PATH, the toolchain, the emulator).
cd "$(dirname "$0")/.."
. tests/sessname.sh
UPDATE=; [ "$1" = "-u" ] && { UPDATE=-u; shift; }
while [ $# -gt 0 ] && issess "$1"; do SESSIONS="${SESSIONS:-} $1"; shift; done
CART=${1:-bin/V32DOS.v32}
BIOS=${2:-$(sh tools/findbios.sh)}    # the stock BIOS: see tools/findbios.sh
[ -f "$CART" ] || { echo "no cartridge: $CART (make first)"; exit 2; }
[ -n "$BIOS" ] && [ -f "$BIOS" ] || { echo "no BIOS: set V32DOS_BIOS (tools/findbios.sh lists where it looks)"; exit 2; }
GOLDEN=${V32SIM_GOLDEN:-}
if [ -z "$GOLDEN" ]; then
    d=$(sh tools/simtools.sh) && [ -f "$d/v32sim-golden.sh" ] && GOLDEN=$d/v32sim-golden.sh    # where: tools/simtools.sh
fi
[ -n "$GOLDEN" ] || { echo "v32sim-golden.sh not found (tools/simtools.sh lists where it looks): set V32SIM_HOME to a v32sim checkout"; exit 2; }
G=tests/golden; case $(basename "$BIOS") in V32BIOS*) G=tests/golden-v32bios;; esac
[ -z "${V32DOS_GOLDEN_DIR:-}" ] || G=$V32DOS_GOLDEN_DIR
# the symbols (the shell's prompt routine is what the sessions wait for) and the C-line map of the cartridge, written by the build
SYM=${CART%.v32}.asm.sym; [ -f "$SYM" ] || SYM=obj/$(basename "${CART%.v32}").asm.sym
DBG=obj/$(basename "${CART%.v32}").vbin.debug
# tests/run-rom.sh: the kernel inside the BIOS runs, not the cartridge's: its symbols and card (and its own golden files)
[ -z "${V32DOS_SYM:-}" ] || { SYM=$V32DOS_SYM; DBG=${V32DOS_SYM%.sym}.debug; }
[ -f "$SYM" ] || { echo "no $SYM: the sessions wait for dos_print_prompt (make the cart first)"; exit 2; }
SDIR=tests
# an empty tests/sessionN.txt is a file a patch deleted (BSD patch, as on macOS, empties it unless given -E): skipped, with a warning,
# so it cannot "pass" as a session with no commands (the zips of 20261124 and 20261125 had nine, with nine empty goldens)
EMPTY=$(find tests -maxdepth 1 -name 'session*.txt' -size 0 | sort)
if [ -n "$EMPTY" ]; then
    echo "skipping empty session files (delete them; apply patches with patch -E or git apply):" $EMPTY
    [ -n "${SESSIONS:-}" ] || SESSIONS=$(find tests -maxdepth 1 -name 'session*.txt' ! -size 0 | sed 's#.*/##; s#\.txt$##' | sort)
fi
if [ -n "${SESSIONS:-}" ]; then
    SDIR=$(mktemp -d "${TMPDIR:-/tmp}/v32dos-sessions.XXXXXX")
    for n in $SESSIONS; do cp "tests/$(sessname "$n").txt" "$SDIR/" || exit 2; done
fi
sh "$GOLDEN" $UPDATE --cart "$CART" --bios "$BIOS" --sessions "$SDIR" --golden "$G" ${V32DOS_PROMPT_ARGS:---prompt-symbol dos_print_prompt} \
    --mask tests/mask.sed --prepare "${V32DOS_PREPARE:-tests/mkcard.sh}" --max-frames "${MAXFRAMES:-40000}" -- ${V32DOS_SIM_ARGS:-} --symbol-file="$SYM" --cart-c-debug="$DBG"
st=$?
[ $st -eq 0 ] || echo "a session failed: replay it with tests/diag.sh N (bt, locals, stats)"
[ "$SDIR" = tests ] || rm -rf "$SDIR"
exit $st
