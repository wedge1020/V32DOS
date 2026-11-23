#!/bin/sh
# tests/frag.sh -- host checks of tools/v32frag.c (no emulator): it scatters the files of memory card and host
# disk images, plain and partitioned, word- and byte-addressed and compressed, and every file must read back the
# same, with bin/v32mem and with v32frag --compare. Needs a C compiler. Usage: sh tests/frag.sh [WORKDIR]
cd "$(dirname "$0")/.." || exit 2
. tools/cols.sh        # fit: status lines are cut to 80 columns (failure details are not)
CC=${CC:-cc}
W=${1:-${TMPDIR:-/tmp}/v32frag-test.$$}
mkdir -p "$W" || exit 2
fail=0
ok()  { fit "ok:   $*"; }
bad() { fit "FAIL: $*"; fail=1; }

$CC -O2 -o "$W/v32frag" tools/v32frag.c || exit 2       # built here, so that a CC=... with sanitizers leaves bin/ alone
$CC -O2 -o "$W/v32mem" tools/v32mem.c || exit 2
$CC -O2 -o "$W/v32mem-disk" -DCARD_WORDS=524288 tools/v32mem.c || exit 2   # a 2 MiB "card": a host disk for these tests
$CC -O2 -o "$W/mkss" tests/mkss.c || exit 2
M=$W/v32mem
F=$W/v32frag

# the files: text and binary, small and large
set -- tests/files/* docs/*.md mod/*.c src/*.c
FILES="$*"

fill() {    # fill TOOL IMAGE PART: insert every file, then delete every third one (gaps of a used volume)
    n=0
    for f in $FILES; do
        n=$((n + 1))
        b=$(basename "$f" | tr 'a-z' 'A-Z' | cut -c1-12)
        "$1" insert "$2" -p "$3" -b "$f" "\\T\\$n$b" >/dev/null 2>&1 || break    # stops when the volume is full
    done
    k=0
    for f in $FILES; do
        k=$((k + 1))
        [ $k -gt $n ] && break
        [ $((k % 3)) -eq 0 ] || continue
        b=$(basename "$f" | tr 'a-z' 'A-Z' | cut -c1-12)
        "$1" delete "$2" -p "$3" "\\T\\$k$b" >/dev/null 2>&1
    done
}

check() {   # check NAME ORIG ARGS...: scatter a copy, compare, look
    name=$1 orig=$2
    shift 2
    cp "$orig" "$W/$name.img"
    if ! $F "$@" --no-backup "$W/$name.img" >"$W/$name.log" 2>&1; then
        bad "$name: v32frag failed"; sed 's/^/      /' "$W/$name.log"; return
    fi
    if cmp -s "$orig" "$W/$name.img"; then bad "$name: the image did not change"; return; fi
    if $F --compare "$orig" "$W/$name.img" "$@" >"$W/$name.cmp" 2>&1; then ok "$name: $(cat "$W/$name.cmp")"
    else bad "$name: files differ"; sed 's/^/      /' "$W/$name.cmp"; fi
    awk '/after:/ { a = 1; next } a && /get stuck/ { s = 1 } { a = 0 } END { exit !s }' "$W/$name.log" &&
        bad "$name: DEFRAG would get stuck on the new layout"
    # v32frag's own "after:" lines, shortened to fit (the log has them in full)
    grep -E "after:|left as it is" "$W/$name.log" | sed -e 's/^ */    /' -e 's/after:  */after: /' -e 's/ file(s)/ files/' \
        -e 's/ gap(s)/ gaps/' -e 's/ words free in / w free, /' -e 's/ bytes free in / B free, /' \
        -e 's/ on every scattered layout tried (the free space is$/ on every layout tried/' | fitcols
}

# A: a plain word-addressed card
$M format "$W/a.memc" >/dev/null && fill $M "$W/a.memc" 1
check card-word "$W/a.memc" -p all
# extract a file with v32mem from the scattered card: the same bytes as the host file
$M extract "$W/card-word.img" -p 1 -b '\T\1BATCH1.BAT' "$W/x.bat" >/dev/null 2>&1
set -- tests/files/*
if cmp -s "$1" "$W/x.bat"; then ok "card-word: v32mem extracts $1 unchanged"; else bad "card-word: v32mem extract differs"; fi

# B: a plain byte-addressed card
$M format "$W/b.memc" --byteaddr >/dev/null && fill $M "$W/b.memc" 1
check card-byte "$W/b.memc"

# C: a partitioned card: word, byte, compressed (word inside), compressed (bytes inside)
$M format "$W/c.memc" >/dev/null
$M partition "$W/c.memc" 48K,48KB,48K,* >/dev/null
"$W/mkss" "$W/c.memc" 3 >/dev/null && "$W/mkss" "$W/c.memc" 4 --byteaddr >/dev/null
for p in 1 2 3 4; do fill $M "$W/c.memc" $p; done
$M parts "$W/c.memc" >"$W/c.parts" 2>&1
check card-parts "$W/c.memc" -p all
check card-parts-p2 "$W/c.memc" -p 2 --order reverse --scatter 50 --gaps 5
for p in 1 2 3 4; do
    $M list "$W/card-parts.img" -p $p >"$W/l$p.new" 2>&1; $M list "$W/c.memc" -p $p >"$W/l$p.old" 2>&1
    if diff "$W/l$p.old" "$W/l$p.new" >/dev/null; then ok "card-parts: v32mem lists volume $p the same"
    else bad "card-parts: v32mem lists volume $p differently"; diff "$W/l$p.old" "$W/l$p.new" | head -5; fi
done

# D: a partitioned host disk (2 MiB, raw words): word, byte
D=$W/v32mem-disk
$D format "$W/d.tmp" >/dev/null 2>&1 || $D format "./$W/d.tmp" >/dev/null
$D partition "$W/d.tmp" 128K,*B >/dev/null
for p in 1 2; do fill $D "$W/d.tmp" $p; done
sz=$(wc -c <"$W/d.tmp" | tr -d ' ')
if [ "$sz" -eq 2097160 ]; then tail -c 2097152 "$W/d.tmp" >"$W/d.img"; else cp "$W/d.tmp" "$W/d.img"; fi
check disk-parts "$W/d.img" -p all
# a partitioned host disk with compressed volumes (word and bytes inside)
$D format "$W/e.tmp" >/dev/null
$D partition "$W/e.tmp" 128K,* >/dev/null
"$W/mkss" "$W/e.tmp" 1 >/dev/null && "$W/mkss" "$W/e.tmp" 2 --byteaddr >/dev/null
for p in 1 2; do fill $D "$W/e.tmp" $p; done
sz=$(wc -c <"$W/e.tmp" | tr -d ' ')
if [ "$sz" -eq 2097160 ]; then tail -c 2097152 "$W/e.tmp" >"$W/e.img"; else cp "$W/e.tmp" "$W/e.img"; fi
check disk-ss "$W/e.img" -p all

# E: a 1 MiB raw file taken as a host disk
$M format "$W/f.memc" --byteaddr >/dev/null && fill $M "$W/f.memc" 1
tail -c 1048576 "$W/f.memc" >"$W/f.img"
check disk-1m "$W/f.img" --disk

# the same seed gives the same image; another seed another one
cp "$W/a.memc" "$W/s1.img"; cp "$W/a.memc" "$W/s2.img"; cp "$W/a.memc" "$W/s3.img"
$F --no-backup "$W/s1.img" >/dev/null; $F --no-backup "$W/s2.img" >/dev/null; $F --seed 7 --no-backup "$W/s3.img" >/dev/null
cmp -s "$W/s1.img" "$W/s2.img" && ok "seed: same seed, same image" || bad "seed: same seed, different images"
cmp -s "$W/s1.img" "$W/s3.img" && bad "seed: another seed, the same image" || ok "seed: another seed, another image"

# in place: IMAGE.bak is the original; -o leaves the input alone; -n writes nothing
cp "$W/a.memc" "$W/g.memc"
$F "$W/g.memc" >/dev/null
cmp -s "$W/a.memc" "$W/g.memc.bak" && ok "backup: IMAGE.bak is the original" || bad "backup: IMAGE.bak missing or changed"
cp "$W/a.memc" "$W/h.memc"
$F -o "$W/h2.memc" "$W/h.memc" >/dev/null
cmp -s "$W/a.memc" "$W/h.memc" && [ -f "$W/h2.memc" ] && ok "-o: the input is untouched" || bad "-o: the input changed"
$F -n -p all "$W/h.memc" >/dev/null
cmp -s "$W/a.memc" "$W/h.memc" && ok "-n: nothing written" || bad "-n: the image changed"

# a damaged volume is left alone: two files on the same words
cp "$W/a.memc" "$W/bad.memc"
if command -v python3 >/dev/null 2>&1; then
python3 - "$W/bad.memc" <<'EOF' 2>/dev/null || true
import struct, sys
p = sys.argv[1]; b = bytearray(open(p, 'rb').read()); h = 8
def w(i): return struct.unpack_from('<I', b, h + 4 * i)[0]
ents = [i for i in range(192) if w(24 + i * 65) != 0 and w(24 + i * 65 + 64) not in (0, 0xFFFFFFFF)]
struct.pack_into('<I', b, h + 4 * (24 + ents[1] * 65 + 63), w(24 + ents[0] * 65 + 63))
open(p, 'wb').write(b)
EOF
if $F --no-backup "$W/bad.memc" 2>&1 | grep -q "damaged entries"; then ok "damaged: refused (CHKDSK first)"; else bad "damaged: not refused"; fi
fi

[ $fail -eq 0 ] && { echo "frag.sh: all passed"; rm -rf "$W"; exit 0; }
echo "frag.sh: failures; the files are in:"; echo "  $W"
exit 1
