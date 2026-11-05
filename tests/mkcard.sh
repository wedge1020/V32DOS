#!/bin/sh
# tests/mkcard.sh CARD.memc -- a formatted memory card holding tests/files/*, in the root (the card every session starts with).
# Called by v32sim's tools/v32sim-golden.sh (--prepare) before each session; needs bin/v32mem (make tools).
cd "$(dirname "$0")/.." || exit 2
[ -x bin/v32mem ] || make tools >/dev/null || exit 2
bin/v32mem format "$1" >/dev/null || exit 1
for f in tests/files/*; do bin/v32mem insert "$1" "$f" "\\$(basename "$f")" >/dev/null || exit 1; done
