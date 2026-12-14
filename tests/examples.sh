#!/bin/sh
# tests/examples.sh [NAME...] -- build and play the tutorial's example programs in v32sim.
#
# For each tests/examples/NAME.cmd (default: all of them):
#   * a fresh card gets every file of the example directory named on the .cmd's first line
#     ("# dir: tutorial/examples/ch24-pong"), in its root;
#   * V32DOS boots on it (bin/V32DOS.v32, the v32kbd keyboard on port 2, gamepad 0 connected), the empty line
#     that ends SETUP's question is typed, and then the rest of NAME.cmd is fed to v32sim as its commands:
#     `kbd type "asm pong.asm\n"`, `continue` (runs to the next prompt), `run N` (N frames), `gamepad 0 right`
#     (toggles a button), `kbd key enter`, `screenshot obj/examples/NAME-title.png`, `console` (prints the text
#     screen) ... (v32sim's README lists them);
#   * then every line of tests/examples/NAME.expect must be somewhere in what v32sim printed (the `console`
#     dumps): "pass NAME" or "FAIL NAME" and the missing lines. The output is kept in obj/examples/NAME.out.
#
# Screenshots taken with `screenshot obj/examples/...` are for reading (and for tutorial/img, copied by hand).
# The examples are not on the cartridge: they live in tutorial/examples/ and are put on the card here.
# Exit status: 0 all passed, 1 a failure, 2 cannot run.
cd "$(dirname "$0")/.." || exit 2
. tools/env.sh >/dev/null 2>&1
SIM=${V32SIM:-$(command -v v32sim)}
BIOS=$(sh tools/findbios.sh)
[ -x "$SIM" ] && [ -n "$BIOS" ] && [ -f bin/V32DOS.v32 ] && [ -x bin/v32mem ] || { echo "examples.sh: need v32sim, a BIOS, bin/V32DOS.v32 and bin/v32mem (make full)"; exit 2; }
mkdir -p obj/examples
if [ $# -eq 0 ]; then
    set --
    for c in tests/examples/*.cmd; do [ -f "$c" ] && set -- "$@" "$(basename "$c" .cmd)"; done
fi
st=0
for n in "$@"; do
    c=tests/examples/$n.cmd
    [ -f "$c" ] || { echo "FAIL $n: no $c"; st=1; continue; }
    dir=$(sed -n '1s/^# dir: *//p' "$c")
    [ -d "$dir" ] || { echo "FAIL $n: the first line of $c must be '# dir: DIRECTORY'"; st=1; continue; }
    card=obj/examples/$n.memc
    bin/v32mem format "$card" >/dev/null || exit 2
    for f in "$dir"/*; do
        [ -f "$f" ] && { bin/v32mem insert "$card" "$f" "\\$(basename "$f" | tr a-z A-Z)" >/dev/null || { echo "FAIL $n: cannot put $f on the card"; st=1; }; }
    done
    { printf 'break dos_print_prompt\nkbd attach 2\ngamepad 0 connect\ncontinue\nrun 30\nkbd type "\\n"\ncontinue\nrun 6\n'
      grep -v '^#' "$c"
      printf 'quit\n'; } > obj/examples/$n.cmds
    "$SIM" -q --batch -x --max-frames=${EXAMPLES_MAX_FRAMES:-200000} -B "$BIOS" --fast -M "$card" \
        --symbol-file=obj/V32DOS.asm.sym bin/V32DOS.v32 < obj/examples/$n.cmds > obj/examples/$n.out 2>&1
    miss=""
    if [ -f tests/examples/$n.expect ]; then
        while IFS= read -r line; do
            [ -z "$line" ] && continue
            grep -qF -- "$line" obj/examples/$n.out || miss="$miss
    missing: $line"
        done < tests/examples/$n.expect
    fi
    if [ -n "$miss" ]; then echo "FAIL $n$miss"; st=1; else echo "pass $n"; fi
done
exit $st
