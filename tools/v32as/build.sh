#!/bin/sh
# tools/v32as/build.sh [SRC_DIR [OUT_DIR]] -- build v32as (the owner's assembler) with cc ONLY.
# SRC_DIR defaults to toolchain/src/v32as; the binary goes to OUT_DIR/v32as (default toolchain/bin).
# The flex/bison output is in SRC_DIR/gen/ (put there by tools/make-bootstrap.sh); when it is missing the generators are run if
# they exist.  GNU readline is used for v32as's interactive mode only when its headers are installed.
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
SRC=${1:-$ROOT/toolchain/src/v32as}; OUT=${2:-$ROOT/toolchain/bin}
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); SRC=$(cd "$SRC" && pwd)
W=${TMPDIR:-/tmp}/v32as-build.$$; mkdir -p "$W/gen"
if [ -f "$SRC/gen/lexer.c" ] && [ -f "$SRC/gen/parser.tab.c" ]; then
    cp "$SRC"/gen/* "$W/gen/"
else
    command -v flex >/dev/null && command -v bison >/dev/null || { echo "v32as: no gen/ in the sources and no flex/bison to make it" >&2; exit 1; }
    ( cd "$W/gen" && bison -d -o parser.tab.c "$SRC/src/parser.y" && flex -o lexer.c "$SRC/src/lexer.l" ) || exit 1
fi
RL=; LRL=
if echo '#include <readline/readline.h>' | cc -E - >/dev/null 2>&1; then RL=-DHAVE_READLINE; LRL=-lreadline; fi
( cd "$W" && cc -O2 -std=gnu11 -w $RL -I"$SRC/inc" -Igen -o "$OUT/v32as" gen/parser.tab.c gen/lexer.c \
      "$SRC"/src/asm.c "$SRC"/src/tables.c "$SRC"/src/pp.c "$SRC"/src/ppexpr.c "$SRC"/src/main.c -lm $LRL ) || { echo "v32as build failed" >&2; exit 1; }
rm -rf "$W"; echo "built $OUT/v32as"
