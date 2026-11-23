#!/bin/sh
# tests/asmdiff.sh -- does ASM.COM (mod/asm.c, run on the PC through examples/asmhost.c)
# write the same module file, byte for byte, as tools/v32mod.c does?
#
#   sh tests/asmdiff.sh [module ...]        (default: every -d and -p module of mod/build.sh,
#                                            and tests/reloc.c)
#
# For each module: bin/v32mod -w DIR builds it (DIR/A.asm is the text CC.COM hands to
# ASM), asmhost runs "ASM -p -o X.COM A.asm" (-d for drivers) and the two files are compared.
# The boot image (bootdemo, -b) is skipped: ASM writes it with -b, which takes a
# different source form (no `os`, no datasym). One PASS/FAIL line each; then a bad .asm
# must give errorlevel 1 and no output file. Exit status: the number of failures (0: all pass).
# Needs v32cc and v32as in PATH (. tools/env.sh).
cd "$(dirname "$0")/.."
. tools/cols.sh        # fit: status lines are cut to 80 columns (failure details are not)
W=${ASMDIFF_DIR:-/tmp/asmdiff.$$}
mkdir -p "$W" bin
${CC:-cc} -O2 -o bin/v32mod tools/v32mod.c || exit 1
${CC:-cc} -O1 -w -I mod -o "$W/asmhost" examples/asmhost.c || exit 1
fail=0
pass=0
one() {                         # kind name source
    k=$1; n=$2; s=$3; inc="-I mod"     # (tests/reloc.c finds dosmod.h there; it is not in tests/files/, which tests/mkcard.sh copies to the session card)
    rm -rf "$W/$n.w"
    if ! bin/v32mod $k $inc -w "$W/$n.w" -o "$W/$n.ref" "$s" > "$W/$n.v32mod.log" 2>&1; then
        fit "FAIL $n (v32mod failed)"; echo "      log: $W/$n.v32mod.log"; fail=$((fail+1)); return
    fi
    rm -f "$W/$n.out"
    timeout 60 "$W/asmhost" "$k -o $W/$n.out $W/$n.w/A.asm" > "$W/$n.asm.log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        fit "FAIL $n (asmhost exit $rc)"; echo "      log: $W/$n.asm.log"; fail=$((fail+1))
    elif ! cmp -s "$W/$n.ref" "$W/$n.out"; then
        fit "FAIL $n (the files differ)"; echo "      $W/$n.ref $W/$n.out"; fail=$((fail+1))
    else
        fit "PASS $n ($(wc -c < "$W/$n.ref" | tr -d ' ') bytes)"; pass=$((pass+1))
    fi
}
if [ $# -gt 0 ]; then
    for m in "$@"; do
        case $m in
            byteaddr|spacesave|v32dev) one -d $m mod/$m.c ;;
            reloc) one -p reloc tests/reloc.c ;;
            *) one -p $m mod/$m.c ;;
        esac
    done
else
    for m in byteaddr spacesave v32dev; do one -d $m mod/$m.c; done
    for m in $(sed -n 's/^for m in \(.*\); do *$/\1/p; s/^for m in \(.*\) \\$/\1/p' mod/build.sh) \
             $(sed -n '/^for m in .*\\$/{n;s/^ *\(.*\); do$/\1/p;}' mod/build.sh); do
        one -p $m mod/$m.c
    done
    one -p reloc tests/reloc.c
fi
# bad sources: errorlevel 1, no output (a syntax error; an undefined .local label, found in the second pass)
bad() {                         # name text
    printf "$2" > "$W/$1.asm"
    rm -f "$W/$1.out"
    timeout 20 "$W/asmhost" "-p -o $W/$1.out $W/$1.asm" > "$W/$1.log" 2>&1
    rc=$?
    if [ $rc -eq 1 ] && [ ! -f "$W/$1.out" ]; then
        fit "PASS $1.asm (errorlevel 1, no output)"; pass=$((pass+1))
    else
        fit "FAIL $1.asm (exit $rc, output $( [ -f "$W/$1.out" ] && echo written || echo none ))"; fail=$((fail+1))
    fi
}
bad bad '_main:\n  mov R0, [__data_base+]\n  frobnicate R1\n  ret\n'
bad badlocal '  datasym __data_base\n_main:\n  mov R0, [__data_base+1]\n  jmp .nowhere\n  ret\n'
fit "asmdiff: $pass passed, $fail failed"
[ $fail -eq 0 ] && rm -rf "$W"
exit $fail
