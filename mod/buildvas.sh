#!/bin/sh
# mod/buildvas.sh -- build V32AS.COM, the host assembler v32as as a V32DOS program module (see the header of mod/vas.c).
#
#   sh mod/buildvas.sh [OUTPUT]          (default obj/mod/V32AS.COM; the work files go to OUTPUT.work)
#
# The recipe of mod/buildcc.sh: v32as's sources (toolchain/src/v32as/src/*.c except ld.c, the linker, and the flex/bison output
# gen/lexer.c, gen/parser.tab.c), UNMODIFIED, with the hosted C library and mod/vas.c, the glue, which comes first so that its
# `os` is data word 0. v32as's main() is renamed v32as_main. Compiled once with -g (the .asm.sym gives the size of the data) and
# packed by `v32mod -A`. Needs v32cc and v32as in PATH (. tools/env.sh).
set -e
cd "$(dirname "$0")/.."
OUT=${1:-obj/mod/V32AS.COM}
W=$OUT.work
V=toolchain/src/v32cc
S=toolchain/src/v32as
mkdir -p "$W" bin
${CC:-cc} -O2 -o bin/v32mod tools/v32mod.c
SRCS=$(ls $S/src/*.c | grep -v '/ld\.c$')
# v32cc 20261205 as it comes leaves the const copy of a struct, made by `const struct X *` inside X's own body, incomplete, so v32as's
# `const struct srcnote *next;` (inc/pp.h, v32as 20261205) cannot be dereferenced (docs/V32CC-VC12.md). The bootstrap carries v32cc with
# the fix (docs/V32CC-VC12.patch); for a v32cc without it (V32SIM_HOME-style overrides, an older archive) the headers are copied into the work
# directory and the one word `const` dropped from that member: v32as's sources stay as they are. A probe decides.
IN_VAS=$S/inc
printf 'struct n { int k; const struct n *x; };\nint f( const struct n *p ) { return p->x->k; }\nint main( void ) { return 0; }\n' > "$W/vc12.c"
if ! v32cc -w --no-build-scripts -o "$W/vc12.asm" "$W/vc12.c" >/dev/null 2>&1; then
    rm -rf "$W/inc"; cp -R $S/inc "$W/inc"
    sed 's/const \(struct srcnote[ ]*\*[ ]*next\)/\1/' "$S/inc/pp.h" > "$W/inc/pp.h"
    IN_VAS=$W/inc
fi
v32cc --hosted -w --nostdinc -I $V/inc -I $V/inc/hosted -I "$IN_VAS" -I $S/gen -I mod \
      --null 0 --data-base 0 --pic-data -Dmain=v32as_main -g \
      -o "$W/V32AS.asm" mod/vas.c $S/gen/parser.tab.c $S/gen/lexer.c $SRCS
bin/v32mod -p -I mod -w "$W" -o "$OUT" -A "$W/V32AS.asm"
echo "$OUT written"
