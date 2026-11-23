#!/bin/sh
# tools/bootstrap.sh BOOTSTRAP.tar.gz -- build the V32DOS toolchain from a bootstrap archive (see docs/BOOTSTRAP.md).
#
# Result in toolchain/:  bin/{v32cc,v32as,v32ld,v32sim,packrom,png2vircon,wav2vircon,v32shot,v32peek,v32orun (+ its
#                        v32run/v32prof/refrun wrappers),StandardBios.v32}  src/ (the unpacked sources)
# v32sim is NOT in the archive: it is the one place for running, testing and debugging, a checkout of its own. Needs
#   V32SIM_HOME=/path/to/v32sim   (default: ../v32sim beside this project)
# whose tools/build-nogen.sh builds v32sim and whose tools/oracle/build.sh builds the stock-core tools (packrom, wav2vircon,
# v32peek, v32shot, the oracle runner v32orun) from src/ComputerSoftware. COMPUTERSOFTWARE=/path/to/a/checkout uses that
# instead of the archive's (the archive's has the v32io patchset; the tools built here do not need it).
# Needs: cc/g++ (C++17), make, python3 (tests, wav2vircon stand-in), libpng + readline dev files.  NOT flex/bison (v32sim's and
# v32as's gen/ are checked in).  SDL2 is optional: without it a Python wav2vircon is installed (assets/*.wav only; same output format).
set -e
ARC=${1:?usage: bootstrap.sh BOOTSTRAP.tar.gz   (V32SIM_HOME=/path/to/v32sim, default ../v32sim)}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
TC="$ROOT/toolchain"
V32SIM_HOME=${V32SIM_HOME:-$(cd "$ROOT/.." 2>/dev/null && pwd)/v32sim}
[ -x "$V32SIM_HOME/tools/oracle/build.sh" ] && [ -f "$V32SIM_HOME/tools/build-nogen.sh" ] || {
    echo "bootstrap: no v32sim at $V32SIM_HOME (set V32SIM_HOME to a v32sim checkout)" >&2; exit 1; }
V32SIM_HOME=$(cd "$V32SIM_HOME" && pwd)
rm -rf "$TC/src"; mkdir -p "$TC/src" "$TC/bin"
# the archive's top directory (V32DOS-bootstrap), so members can be named exactly: BSD tar (macOS) has no --wildcards
TOP=$(tar -tzf "$ARC" | sed -n '1{s|^\./||;s|/.*||;p;}')
[ -n "$TOP" ] || { echo "bootstrap: cannot read $ARC" >&2; exit 1; }
tar -xzf "$ARC" -C "$TC/src" --strip-components=2 "$TOP/src"
for p in v32cc v32as ComputerSoftware; do [ -d "$TC/src/$p" ] || { echo "bootstrap: archive has no src/$p" >&2; exit 1; }; done
tar -xzf "$ARC" -C "$TC" --strip-components=1 "$TOP/tools/wav2vircon.py" 2>/dev/null || true

echo "== v32cc (compiler + ISO libc)"
( cd "$TC/src/v32cc" && make -s >/dev/null )
cp -f "$TC/src/v32cc/bin/v32cc" "$TC/bin/"        # a copy is fine since v32cc 20261025 (it canonicalises include paths)
# v32cc finds include/ and lib/ relative to its own (resolved) location, so link the support dirs next to the copy
for d in inc include; do [ -d "$TC/src/v32cc/$d" ] && ln -sfn "$TC/src/v32cc/$d" "$TC/$d"; done   # inc/ since v32cc 20261025, include/ before
ln -sfn "$TC/src/v32cc/bin/lib" "$TC/lib"

if [ -d "$TC/src/v32opt" ]; then
    echo "== v32opt (assembly optimizer: make opt, make bios-opt)"
    ( cd "$TC/src/v32opt" && make -s >/dev/null 2>&1 ) && cp -f "$TC/src/v32opt/bin/v32opt" "$TC/bin/" || echo "note: v32opt not built: make opt / make bios-opt are not available"
fi

echo "== v32as + v32ld"
sh "$ROOT/tools/v32as/build.sh" "$TC/src/v32as" "$TC/bin"
cc -O2 -w -o "$TC/bin/v32ld" "$TC/src/v32as/src/ld.c"


echo "== v32sim ($V32SIM_HOME: the one place for running, testing and debugging; tests/run.sh, tools/profile.py)"
if sh "$V32SIM_HOME/tools/build-nogen.sh" "$TC/bin"; then :; else echo "note: v32sim not built (needs libreadline-dev); tests/run.sh will not run"; fi

echo "== stock Vircon32 tools (packrom, wav2vircon, StandardBios, v32peek, v32shot), built by v32sim's tools/oracle/build.sh"
CS=${COMPUTERSOFTWARE:-$TC/src/ComputerSoftware}; DT="$CS/DevelopmentTools"
[ -d "$DT" ] || { echo "bootstrap: no ComputerSoftware at $CS" >&2; exit 1; }
ONLY="packrom wav2vircon v32orun" sh "$V32SIM_HOME/tools/oracle/build.sh" "$CS" "$TC/bin" >/dev/null \
    || echo "note: the oracle tools were not built (packrom is needed for every cartridge)"
# png2vircon (not in the oracle build): needs libpng; the SDL shim is v32sim's
g++ -O2 -std=c++17 -w -I"$V32SIM_HOME/tools/oracle/shim" -I"$DT" -I"$CS" -I"$DT/DevToolsInfrastructure" \
    "$DT/PNG2Vircon/png2vircon.cpp" "$DT"/DevToolsInfrastructure/*.cpp -lpng -o "$TC/bin/png2vircon" \
    || echo "note: png2vircon not built (needs libpng-dev): assets/*.png cannot be converted"
if [ ! -x "$TC/bin/wav2vircon" ]; then
    echo "note: no SDL2 -> installing the Python wav2vircon stand-in"
    cp "$ROOT/tools/wav2vircon.py" "$TC/bin/wavtovircon.tmp" && mv "$TC/bin/wavtovircon.tmp" "$TC/bin/wav2vircon"; chmod +x "$TC/bin/wav2vircon"
fi
echo "toolchain ready: $TC/bin   (. tools/env.sh puts it on PATH)"
"$TC/bin/v32cc" --version 2>&1 | head -1 || true
