#!/bin/sh
# tests/shots.sh BIOS OUTDIR   -- 21 screenshots of the BIOS (boot, F8 menu, SETUP walk-through) as PPM files.
# Compare two builds with   sh tests/shots.sh A.v32 /tmp/a; sh tests/shots.sh B.v32 /tmp/b; tests/shots.sh --cmp /tmp/a /tmp/b
cd "$(dirname "$0")"
if [ "$1" = "--cmp" ]; then
    ok=0; bad=0
    for f in "$2"/*.ppm; do
        if cmp -s "$f" "$3/$(basename "$f")"; then ok=$((ok+1)); else bad=$((bad+1)); echo "DIFF $(basename "$f")"; fi
    done
    echo "$ok identical, $bad different"; [ $bad = 0 ]; exit
fi
BIOS=$(cd "$(dirname "$1")" && pwd)/$(basename "$1"); OUT=$2; mkdir -p "$OUT"
for s in boot f8 setup; do
    v32shot "$BIOS" carts/snake.v32 scripts/$s.script "$OUT/$s" 60 100 140 175 220 260 400 >/dev/null
done
ls "$OUT"/*.ppm | wc -l
