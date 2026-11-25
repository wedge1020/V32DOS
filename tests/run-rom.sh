#!/bin/sh
# tests/run-rom.sh [-u] [SESSION...] [CART [BIOS]] -- the sessions with the V32DOS kernel inside V32BIOS running (not the
# cartridge's own): the card's settings put MEM: first in the boot order (tests/mkcard-rom.sh), so V32BIOS starts its ROM
# kernel from the card with the cartridge in, and C: is the data volume at the end of the cartridge (tools/mkcartvol.sh).
# The golden files are tests/golden-rom/. Needs bin/V32BIOS.v32 (make bios) and its kernel's symbols (made here).
cd "$(dirname "$0")/.."
. tests/sessname.sh
ARGS=; UPDATE=; [ "$1" = "-u" ] && { UPDATE=-u; shift; }
while [ $# -gt 0 ] && issess "$1"; do ARGS="$ARGS $1"; shift; done
# every session but 04: it copies the whole of C:\DOS onto a compressed volume, more than the room of the (partitioned, v32dev
# mailbox reserved) card these runs need
if [ -z "$ARGS" ]; then
    for f in tests/session*.txt; do n=$(basename "$f" .txt); [ "$(sessname "$n")" = session04 ] || ARGS="$ARGS $n"; done
fi
CART=${1:-bin/V32DOS.v32}
BIOS=${2:-bios/bin/V32BIOS.v32}
[ -f "$BIOS" ] && [ -f bios/obj/kernel.asm ] || { echo "no V32BIOS (make bios)"; exit 2; }
mkdir -p obj/romsym
v32as -g -b -o obj/romsym/kernel.vbin bios/obj/kernel.asm >/dev/null 2>&1 || { echo "run-rom: cannot assemble the kernel's symbols"; exit 2; }
# the prompt routine, by address (the symbol file of a kernel linked into the BIOS has no labels v32sim can break on)
PROMPT=$(sed -n 's/^F,dos_print_prompt_s0,\(0x[0-9A-Fa-f]*\),.*/\1/p' obj/romsym/kernel.vbin.sym)
[ -n "$PROMPT" ] || { echo "run-rom: no dos_print_prompt in the kernel's symbols"; exit 2; }
V32DOS_PROMPT_ARGS="--prompt-symbol $PROMPT" V32DOS_SYM=$(pwd)/obj/romsym/kernel.vbin.sym V32DOS_PREPARE=tests/mkcard-rom.sh V32DOS_GOLDEN_DIR=tests/golden-rom \
    exec sh tests/run.sh $UPDATE $ARGS "$CART" "$BIOS"
