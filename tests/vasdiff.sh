#!/bin/sh
# tests/vasdiff.sh -- the differential test of V32AS.COM (docs/ASM-NOTES.md): the same assembly through V32AS on the console
# (v32sim; the cartridge's C:\CC\V32AS.COM, run as V32AS) and through the host v32as; every file the two write must be the same,
# byte for byte (the VBIN, the -g debug files, --symbols/--symbols-all, -r, a -c object).
#
#   sh tests/vasdiff.sh [CART [BIOS]]         (after make; needs . tools/env.sh)
cd "$(dirname "$0")/.." || exit 2
. tools/cols.sh        # fit: status lines are cut to 80 columns (failure details are not)
CART=${1:-bin/V32DOS.v32}
BIOS=${2:-$(sh tools/findbios.sh)}    # the stock BIOS: see tools/findbios.sh
SYM=obj/V32DOS.asm.sym
[ -n "$BIOS" ] && [ -f "$BIOS" ] || { echo "no BIOS: set V32DOS_BIOS (tools/findbios.sh lists where it looks)"; exit 2; }
TOOLS=$(sh tools/simtools.sh) || { echo "v32sim's tools not found (see tools/simtools.sh)"; exit 2; }
W=${TMPDIR:-/tmp}/vasdiff.$$; mkdir -p "$W/host"
trap 'rm -rf "$W"' EXIT
[ -x bin/v32mem ] || make tools >/dev/null || exit 2
# the inputs: v32cc's assembly of a module, a bigger one, another module, and v32as's own test sources (macros, conditionals)
cp obj/mod/echo.work/A.asm "$W/ECHO.ASM"; cp obj/mod/dir.work/A.asm "$W/DIR.ASM"; cp obj/mod/more.work/A.asm "$W/MORE.ASM"
cp tests/vas/MACRO.ASM "$W/MACRO.ASM"     # v32as's tests/std/macro_directive.asm, kept here: no v32as checkout needed
# CASE NAME|options|input   (the output name is OUT<n>.VBN; every file called OUT<n>* is compared)
cat > "$W/cases.txt" <<'EOT'
-o OUT1.VBN ECHO.ASM
-g -o OUT2.VBN DIR.ASM
-b -g -o OUT3.VBN DIR.ASM
--symbols OUT4.SYM --symbols-all -o OUT4.VBN DIR.ASM
-r OUT5.REL -o OUT5.VBN ECHO.ASM
-c -o OUT6.OBJ DIR.ASM
-o OUT7.VBN MACRO.ASM
-g -r OUT8.REL -o OUT8.VBN MORE.ASM
EOT
bin/v32mem format "$W/card.memc" >/dev/null || exit 2
for f in ECHO.ASM DIR.ASM MORE.ASM MACRO.ASM; do bin/v32mem insert "$W/card.memc" "$W/$f" "\\$f" >/dev/null || exit 2; done
{ echo "mem:"; } > "$W/session.txt"
n=0
while read -r line; do
    n=$((n + 1))
    ( cd "$W/host" && cp ../*.ASM . && v32as $line >/dev/null 2>&1 ) || { fit "FAIL case $n: the host v32as failed on: $line"; exit 1; }
    echo "v32as $line" >> "$W/session.txt"
done < "$W/cases.txt"
python3 -I "$TOOLS/v32sim-session.py" --prompt-symbol dos_print_prompt --file "$W/s.cmd" "$W/session.txt" || exit 2
v32sim -q --batch -x --max-frames=${MAXFRAMES:-80000} -B "$BIOS" --fast -M "$W/card.memc" --symbol-file="$SYM" "$CART" < "$W/s.cmd" > "$W/screen.txt" 2> "$W/err.txt"
[ $? -eq 0 ] || { echo "FAIL: v32sim (see the screen below)"; tail -20 "$W/screen.txt"; cat "$W/err.txt"; exit 1; }
fail=0; n=0
while read -r line; do
    n=$((n + 1)); ok=1; cnt=0
    for h in "$W"/host/OUT$n*; do
        [ -f "$h" ] || continue
        b=$(basename "$h"); cnt=$((cnt + 1))
        bin/v32mem extract "$W/card.memc" "\\$b" "$W/$b" >/dev/null 2>&1 && cmp -s "$W/$b" "$h" || { ok=0; echo "  differs or missing: $b"; }
    done
    if [ $ok = 1 ] && [ $cnt -gt 0 ]; then fit "PASS v32as $line ($cnt file(s))"; else fit "FAIL v32as $line"; fail=1; fi
done < "$W/cases.txt"
exit $fail
