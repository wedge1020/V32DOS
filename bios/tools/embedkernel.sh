#!/bin/sh
# embedkernel.sh -- link a V32DOS kernel into the BIOS: the BIOS: boot device.
#
#   sh tools/embedkernel.sh KERNEL.asm [window]       (run in the BIOS directory, after the BIOS is built)
#
# KERNEL.asm is the V32DOS cartridge's assembly (obj/V32DOS.asm of the V32DOS project). It is
# assembled for the BIOS's address range behind `window` words of padding (default 393216,
# which is where the kernel then starts: 0x10000000 + window), the BIOS's code is put into
# the padding (tools/v32link.c in the V32DOS project: V32DOS_TOOLS, default ../tools), and the
# BIOS ROM is packed again. The BIOS has to be built first (Make.sh); this replaces
# obj/V32BIOS.vbin and bin/V32BIOS.v32. Needs v32as and packrom in the PATH.
set -e
cd "$(dirname "$0")/.."
ASM=${1:?usage: embedkernel.sh KERNEL.asm [window]}
WINDOW=${2:-393216}
T=${V32DOS_TOOLS:-../tools}
mkdir -p obj
rm -rf obj/romvol-link
cc -O2 -o obj/romvol-link "$T/v32link.c" || { echo "embedkernel: cannot build obj/romvol-link (ls -ld obj obj/romvol-link):" >&2; ls -ld obj obj/romvol-link >&2; exit 1; }
# obj/V32BIOS.vbin is either a fresh BIOS (Make.sh just made it) or the result of the last
# run of this script: keep the fresh one as the base to link into
if [ ! -f obj/V32BIOS.linked.vbin ] || ! cmp -s obj/V32BIOS.vbin obj/V32BIOS.linked.vbin; then
    cp obj/V32BIOS.vbin obj/V32BIOS.base.vbin
fi
{
    echo "; the BIOS's window: the BIOS code is linked in here"
    i=0
    while [ $i -lt $((WINDOW / 16)) ]; do
        echo "  integer 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0"
        i=$((i + 1))
    done
    cat "$ASM"
} > obj/kernel.asm
v32as -b -o obj/kernel.vbin obj/kernel.asm
# (not `| tee`: a pipe would hide v32link's exit status). The status line is the tool's own, cut down to fit 80 columns unless V32DOS_VERBOSE.
obj/romvol-link obj/V32BIOS.base.vbin obj/kernel.vbin "$WINDOW" obj/V32BIOS.linked.vbin > obj/link.log || { cat obj/link.log; exit 1; }
if [ -n "${V32DOS_VERBOSE:-}" ]; then cat obj/link.log
else
    sed -E 's/ words in a window of ([0-9]+), kernel at (0x[0-9A-Fa-f]+), ([0-9]+) words in all \(([0-9]+)% of the BIOS ROM\)/ words, window \1, kernel \2, all \3 (\4%)/' obj/link.log
fi
# the BIOS code and the ROM volume (B:, with EXAMPLES\ and romvol-extra/) share the window: leave 10% of it
used=$(sed -n 's/^v32link: BIOS \([0-9]*\) words.*/\1/p' obj/link.log)
if [ -n "$used" ] && [ $((used * 10)) -gt $((WINDOW * 9)) ]; then
    echo "embedkernel: the BIOS and its ROM volume use $used of the $WINDOW words of the window (over 90%): take files out of romvol-extra/ or widen the window" >&2
    exit 1
fi
cp obj/V32BIOS.linked.vbin obj/V32BIOS.vbin
packrom obj/V32BIOS.xml -o bin/V32BIOS.v32
