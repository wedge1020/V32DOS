#!/bin/sh
# tools/modsym.sh -- a v32sim symbol file for a module: its labels and its global variables, by name.
#
#   sh tools/modsym.sh NAME [CODE_BASE [DATA_BASE]]      NAME: the module as in mod/build.sh (echo, basic, ...)
#   writes obj/mod/NAME.sym (obj/modO/NAME.sym with MODDIR=obj/modO) and prints its name
#
# A module is built from obj/mod/NAME.work/A.asm; `v32as --symbols --symbols-all` (v32as 2026-11-09 and later) lists its labels
# at 0x20000000 + the word offset, and every `%define global_NAME N` as kind V with the data offset N in the address column.
# The module runs at an address the loader chooses, so give the bases of a run to get absolute ones (CODE_BASE: the lowest
# RAM address the module executes, as tools/profile.py finds it; DATA_BASE: the address of data word 0); without them the file
# keeps the module-relative numbers. Use it as `v32sim --symbol-file=obj/mod/NAME.sym ...`, then `print global_x`, `watch`, `x`.
set -e
NAME=${1:?usage: modsym.sh NAME [CODE_BASE [DATA_BASE]]}
CB=${2:-}; DB=${3:-}
D=${MODDIR:-obj/mod}
A=$D/$NAME.work/A.asm
[ -f "$A" ] || { echo "modsym: $A not found (make mods first)" >&2; exit 1; }
T=$(mktemp "${TMPDIR:-/tmp}/modsym.XXXXXX"); trap 'rm -f "$T" "$T.vbin"' EXIT
v32as --symbols="$T" --symbols-all -o "$T.vbin" "$A" >/dev/null
OUT=$D/$NAME.sym
if [ -z "$CB" ]; then cp "$T" "$OUT"; else
    awk -F, -v cb="$CB" -v db="${DB:-}" 'function hex(s,  i,c,n,d){ s=tolower(s); sub(/^0x/,"",s); n=0
            for(i=1;i<=length(s);i++){ c=substr(s,i,1); d=index("0123456789abcdef",c)-1; n=n*16+d } return n }
        BEGIN { OFS=","; cbn = (cb ~ /^0x/) ? hex(cb) : cb+0; dbn = (db == "") ? -1 : ((db ~ /^0x/) ? hex(db) : db+0) }
        $3=="V" { if (dbn >= 0) printf "0x%08X,%s,V\n", dbn + hex($1), $2; next }
        { printf "0x%08X,%s,%s\n", cbn + hex($1) - 536870912, $2, $3 }' "$T" | sort -t, -k1,1 > "$OUT"
fi
echo "$OUT"
