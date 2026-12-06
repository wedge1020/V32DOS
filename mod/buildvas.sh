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
# Needs the v32cc of the bootstrap: it completes the const copy of a struct made inside the struct's own body (docs/V32CC-VC12.md).
IN_VAS=$S/inc
v32cc --hosted -w --nostdinc -I $V/inc -I $V/inc/hosted -I "$IN_VAS" -I $S/gen -I mod \
      --null 0 --data-base 0 --pic-data -Dmain=v32as_main -g \
      -o "$W/V32AS.asm" mod/vas.c $S/gen/parser.tab.c $S/gen/lexer.c $SRCS
bin/v32mod -p -I mod -w "$W" -o "$OUT" -A "$W/V32AS.asm"
echo "$OUT written"
