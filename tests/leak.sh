#!/bin/sh
# tests/leak.sh [-n N] [CART] [-- COMMAND...] -- does a command leave heap behind?  Needs a cart built with HEAPCHECK=1
# (make full HEAPCHECK=1: the TLSF heap, which logs the words in use after every command, V32DOS.c heap_audit).
#
# For each command (default: the list below; or the ones after --), a session types it 1 + N times (N=3) on the test card
# (tests/mkcard.sh), then v32sim prints the kernel's log with three --dump options in one run (repeatable since v32sim
# 20261213). The first time is the warm-up: a first use may set up something that stays (a driver, a cache). After it, the
# words in use must not grow: if they do, the command leaks that many words per run.  A bad free or a broken heap (heapcheck_bad)
# fails it too.  Exit status: 0 no leak, 1 a leak or a heap error, 2 cannot run.
cd "$(dirname "$0")/.." || exit 2
N=3; [ "$1" = "-n" ] && { N=$2; shift 2; }
CART=bin/V32DOS.v32; [ $# -gt 0 ] && [ "$1" != "--" ] && { CART=$1; shift; }
[ "$1" = "--" ] && shift
SYM=obj/$(basename "${CART%.v32}").asm.sym; DBG=obj/$(basename "${CART%.v32}").vbin.debug
BIOS=$(sh tools/findbios.sh); T=$(sh tools/simtools.sh); SIM=${V32SIM:-v32sim}
[ -f "$CART" ] && [ -f "$SYM" ] && [ -n "$BIOS" ] && [ -f "$T/v32sim-session.py" ] || { echo "leak.sh: need $CART and $SYM (make), a BIOS and v32sim's tools"; exit 2; }
grep -q 'heapcheck_log' "$SYM" || { echo "leak.sh: $CART was not built with HEAPCHECK=1 (make full HEAPCHECK=1)"; exit 2; }
if [ $# -eq 0 ]; then
    set -- "dir" "dir c:\\dos" "type hello.asm" "copy hello.asm ram:x" "del ram:x" "md ram:\\w" "rd ram:\\w" \
           "find \"MOV\" hello.asm" "sort < t.bas" "mem" "free" "ver" "help" \
           "chkdsk mem:" "tree c:\\" "fc tokc1.bas tokc2.bas" "xcopy c:\\dos ram:\\d /s /y" "basic t.bas" "asm hello.asm" \
           "echo hi > ram:e" "set a=1" "cd ram:\\" "call batch1.bat" "edit"
fi
W=$(mktemp -d); [ -n "$LEAK_KEEP" ] || trap 'rm -rf "$W"' EXIT; [ -n "$LEAK_KEEP" ] && echo "work: $W"
st=0
for c in "$@"; do
    { echo; i=0; while [ $i -le "$N" ]; do echo "$c"; i=$((i+1)); done; } > "$W/session.txt"
    python3 -I "$T/v32sim-session.py" --prompt-symbol dos_print_prompt --file "$W/s.cmd" "$W/session.txt" || exit 2
    sh tests/mkcard.sh "$W/card.memc" || exit 2
    "$SIM" -q --batch -x --max-frames=40000 -B "$BIOS" --fast -M "$W/card.memc" --symbol-file="$SYM" --cart-c-debug="$DBG" \
        --dump=1@heapcheck_n --dump=1@heapcheck_bad --dump=64@heapcheck_log "$CART" < "$W/s.cmd" > "$W/out" 2> "$W/err"
    r=$?
    # the dumps are the last 66 lines: n, bad, then the log
    tail -66 "$W/out" > "$W/d"
    n=$(sed -n 1p "$W/d"); bad=$(sed -n 2p "$W/d"); case $n in ""|*[!0-9]*) n=0;; esac
    [ "$n" -gt "$N" ] && first=$(sed -n "$((2 + n - N))p" "$W/d"); last=$(sed -n "$((2 + n))p" "$W/d")
    if [ $r -ne 0 ] || [ -z "$n" ] || [ "$n" -lt $((N + 1)) ]; then
        printf '%-28s cannot tell (v32sim status %s, %s commands logged)\n' "$c" "$r" "$n"; st=1; continue; fi
    grow=$(( (last - first) / N ))
    if [ "$bad" -ne 0 ]; then printf '%-28s HEAP ERROR (%s)\n' "$c" "$bad"; st=1
    elif [ "$grow" -gt 0 ]; then printf '%-28s LEAKS %s words per run (%s -> %s in use)\n' "$c" "$grow" "$first" "$last"; st=1
    else printf '%-28s ok (%s words in use)\n' "$c" "$last"; fi
done
exit $st
