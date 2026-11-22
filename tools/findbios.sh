#!/bin/sh
# tools/findbios.sh -- print the stock Vircon32 BIOS (StandardBios.v32) the test scripts run the cartridge with; exit 1 when
# there is none. Looked for, in this order: $V32DOS_BIOS (when that file is there), StandardBios.v32 in the PATH,
# toolchain/bin/StandardBios.v32 (`make bootstrap`), the emulator's /usr/local/Vircon32/Emulator/Bios/StandardBios.v32
# (EMU= in bios/Makefile; V32DOS_EMU overrides the emulator directory).
cd "$(dirname "$0")/.." || exit 1
for f in "${V32DOS_BIOS:-}" "$(command -v StandardBios.v32 2>/dev/null)" toolchain/bin/StandardBios.v32 \
         "${V32DOS_EMU:-/usr/local/Vircon32/Emulator}/Bios/StandardBios.v32"; do
    if [ -n "$f" ] && [ -f "$f" ]; then
        case $f in /*) echo "$f" ;; *) echo "$(pwd)/$f" ;; esac
        exit 0
    fi
done
exit 1
