#!/bin/sh
# mkcartvol.sh -- build obj/cartvol.bin, the data volume at the end of the cartridge (C: for the kernel in V32BIOS)
#
#   sh tools/mkcartvol.sh          (run in the project directory, after mod/build.sh and mod/buildcc.sh)
#
# The V32DOS inside V32BIOS has no modules or compiler of its own: its C: would hold six stubs. The cartridge
# therefore carries the files of C: as a byte-addressed V32DOS volume (the format of B:, the BIOS ROM disk),
# appended to the program ROM by the Makefile. The kernel in the BIOS finds it from the end of the program ROM
# (src/fs.c dfs_mount_cartrom). Contents: the install set of B: (tools/stage -- bios/tools/stageromvol.py), then
# \DOS\CC.BAT, \DOS\V32AS.BAT, \CC (CC.COM, V32AS.COM, the samples), \INC and \GAMES.
set -e
cd "$(dirname "$0")/.."
ROOT=$(pwd)
OUT=${1:-obj/cartvol.bin}
W=obj/cartvol-$(basename "${1:-obj/cartvol.bin}" .bin).d
rm -rf "$W"
mkdir -p "$W" obj
cc -O2 -DCARD_WORDS=1048576L -o obj/cartvol-mem tools/v32mem.c
cc -O2 -o obj/cartvol-rom tools/v32rom.c
( cd "$W" && V32DOS_MODDIR="$ROOT/${MODDIR:-obj/mod}" python3 "$ROOT/bios/tools/stageromvol.py" "$ROOT" >/dev/null )
R=$W/romvol
# the texts of C: that B: does not carry
python3 - "$ROOT" "$R" <<'PY'
import ast, re, sys, os
root, r = sys.argv[1], sys.argv[2]
fs = open(os.path.join(root, "src/fs.c")).read()
def cstr(name):
    m = re.search(r"static char \*%s =\s*((?:\"(?:[^\"\\]|\\.)*\"\s*)+);" % name, fs)
    return "".join(ast.literal_eval(s) for s in re.findall(r"\"(?:[^\"\\]|\\.)*\"", m.group(1)))
for n, f in (("cart_ccbat", "DOS/CC.BAT"), ("cart_vasbat", "DOS/V32AS.BAT"), ("cart_configsys", "CONFIG.SYS"), ("cart_autoexec", "AUTOEXEC.BAT")):
    open(os.path.join(r, f), "w", newline="").write(cstr(n))
PY
# C:\DOS\SETUP.COM, as on the cartridge (B: keeps it at its root)
mv $R/SETUP.COM $R/DOS/SETUP.COM
mkdir -p $R/CC $R/INC
cp obj/mod/CC.COM $R/CC/CC.COM
cp obj/mod/V32AS.COM $R/CC/V32AS.COM
SAMPLES="mod/hello.c:HELLO.C mod/ver.c:VER.C mod/cls.c:CLS.C tests/reloc.c:TABLES.C examples/api.c:API.C examples/libtest.c:LIBTEST.C examples/objmain.c:OBJMAIN.C examples/objutil.c:OBJUTIL.C"
for s in $SAMPLES; do cp "${s%%:*}" "$R/CC/${s##*:}"; done
V=toolchain/src/v32cc
for f in mod/dosmod.h mod/dosapi.h mod/inc/stdio.h mod/inc/string.h mod/inc/ctype.h mod/inc/stdlib.h mod/inc/assert.h $V/inc/stdarg.h $V/inc/stddef.h $V/inc/limits.h $V/inc/stdbool.h $V/inc/stdint.h; do
    cp "$f" "$R/INC/$(basename "$f" | tr a-z A-Z)"
done
if [ -f games/ZORK1.Z3 ]; then mkdir -p $R/GAMES; cp games/ZORK1.Z3 $R/GAMES/ZORK1.Z3; fi
IMG=$W/cartvol.memc
obj/cartvol-mem format "$IMG" --byteaddr >/dev/null
( cd "$R" && find . -type f | sort ) | while read -r f; do
    p=$(echo "${f#./}" | tr '/' '\\')
    obj/cartvol-mem insert "$IMG" "$R/${f#./}" "\\$p" -b >/dev/null
done
obj/cartvol-rom -b "$IMG" "$OUT"
