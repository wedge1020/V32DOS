#!/bin/sh
# tools/make-bootstrap.sh -- pack the prerequisite sources of V32DOS into ONE slim "bootstrap" archive.
#
#   tools/make-bootstrap.sh [--from OLD.tar.gz] INPUT_DIR [OUTPUT.tar.gz]
#
# INPUT_DIR holds the project archives (any file name containing the key) or already-extracted project directories:
#
#     v32cc  v32as  v32sim  ComputerSoftware  v32opt (optional: without it, no optimized builds)
#
# (v32cxx is not in it any more: V32DOS builds with v32cc --hosted, so v32c++ and its libc are not needed; an older --from archive's
# src/v32cxx is left behind. v32sim IS in it, cut without .git/obj/bin/bios/cart/screenshots: tools/bootstrap.sh builds v32sim and the
# stock-core tools from that copy -- the archive stays self-contained. A live checkout can replace it at bootstrap time: V32SIM_HOME.)
#
# A file KEY*.patch in INPUT_DIR (a unified diff, -p1 from the project's root) is applied to that project after it is cut from its zip.
# A key that is NOT in INPUT_DIR is taken from OLD.tar.gz (--from: the last bootstrap, or a v32nix one: it has the same
# src/<project>/ layout), so a new v32cc zip alone is enough to re-cut. Every project has to come from somewhere.
# Output (default ./V32DOS-bootstrap-<date>.tar.gz) unpacks to  V32DOS-bootstrap/  containing
#     src/<project>/     slimmed sources (no binaries, translations, demos or build products)
#     tools/             wav2vircon.py (a stand-in for the SDL2 one), kept here so a bare archive is enough
#     MANIFEST.txt       sha256 of every source archive used, file count of every project
#     README.md          what is where, and how to build it (tools/bootstrap.sh does)
# Making one needs flex and bison ONLY when v32as is cut from a zip (the generated scanners/parsers are put
# in each project's gen/ so that building from the archive needs a C compiler alone). v32sim commits its own gen/: it is
# checked to be in the cut, and made with flex/bison only if it is missing.
set -e
FROM=""
if [ "$1" = "--from" ]; then FROM=${2:?--from needs OLD.tar.gz}; shift 2; fi
IN=${1:?usage: make-bootstrap.sh [--from OLD.tar.gz] INPUT_DIR [OUTPUT.tar.gz]}
IN=$(cd "$IN" && pwd)                          # absolute: the patches are applied from inside the cut
OUT=${2:-$(pwd)/V32DOS-bootstrap-$(date +%Y%m%d).tar.gz}
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
B="$W/V32DOS-bootstrap"; mkdir -p "$W/raw" "$B/src" "$B/tools"
: > "$B/MANIFEST.txt"
if [ -n "$FROM" ]; then
    mkdir -p "$W/old"; tar -xzf "$FROM" -C "$W/old" 2>/dev/null
    OLD=$(ls -d "$W"/old/*/ | head -1)       # V32DOS-bootstrap/ or v32nix-bootstrap/
fi
sha256() {   # portable: GNU sha256sum, or shasum / openssl (macOS)
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -c1-64
    elif command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -c1-64
    else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi
}
have() { for f in "$IN"/*"$1"*; do case $f in *.patch) continue ;; esac; [ -e "$f" ] && return 0; done; return 1; }

get() {   # get KEY -> echoes the extracted directory
    key=$1; found=""
    for f in "$IN"/*"$key"*; do
        [ -e "$f" ] || continue
        case $f in *.patch) continue ;; esac     # patches for a project are applied by cutproj, they are not the project
        if [ -d "$f" ]; then found=$f
        else
            d="$W/raw/$key"; mkdir -p "$d"; unzip -q -o "$f" -d "$d"
            echo "$key  $(sha256 "$f" | cut -c1-16)  $(basename "$f")" >> "$B/MANIFEST.txt"
            found=$d
        fi
        break
    done
    # descend through single wrapper directories
    while [ "$(ls -A "$found" | wc -l)" = 1 ] && [ -d "$found/$(ls -A "$found")" ]; do found="$found/$(ls -A "$found")"; done
    echo "$found"
}
slim() {  # slim SRC DST exclude-patterns...
    s_=$1; t_=$2; shift 2
    ex=""; for p in "$@"; do ex="$ex --exclude=$p"; done
    mkdir -p "$t_"; ( cd "$s_" && tar $ex -cf - . ) | tar -xf - -C "$t_"
}
cutproj() {  # cutproj KEY DIRNAME exclude-patterns...
    k=$1; d=$2; shift 2
    if have "$k"; then
        echo "  cutting $k from $IN" >&2
        slim "$(get "$k")" "$B/src/$d" "$@"
        eval "CUT_$d=1"
        # INPUT_DIR/*KEY*.patch (in file-name order, -p1 from the project's root) are applied to the cut, and the manifest says which: the
        # way to carry a fix that the upstream project does not have yet (the request and the patch are in docs/, V32CC-VC12.md)
        for p_ in "$IN"/*"$k"*.patch; do
            [ -e "$p_" ] || continue
            ( cd "$B/src/$d" && patch -p1 -s -E < "$p_" ) || { echo "make-bootstrap: $(basename "$p_") does not apply to $k" >&2; exit 1; }
            echo "$k  patched: $(sha256 "$p_" | cut -c1-16)  $(basename "$p_")" >> "$B/MANIFEST.txt"
            echo "  patched $k with $(basename "$p_")" >&2
        done
    elif [ -n "$FROM" ] && [ -d "$OLD/src/$d" ]; then
        echo "  taking $k from $FROM" >&2
        cp -r "$OLD/src/$d" "$B/src/$d"
        # keep the sha256 / zip name the old manifest recorded; a line that already says "carried over" stays as it is
        o_=$(grep "^$k  " "$OLD/MANIFEST.txt" 2>/dev/null | grep -v ' files$' | head -1)
        case $o_ in
            "")             echo "$k  (carried over from $(basename "$FROM"))" >> "$B/MANIFEST.txt" ;;
            *carried\ over*) echo "$o_" >> "$B/MANIFEST.txt" ;;
            *)              echo "$o_  (carried over from $(basename "$FROM"))" >> "$B/MANIFEST.txt" ;;
        esac
    else
        echo "make-bootstrap: no $k in $IN and none to carry over (--from)" >&2; exit 1
    fi
}
gen() {   # gen DIR -- flex/bison output into gen/, for the projects cut from a zip in this run
    d="$B/src/$1"
    eval "[ \"\${CUT_$1:-}\" = 1 ]" || return 0
    case $1 in v32sim) [ -f "$d/gen/parser.c" ] && [ -f "$d/gen/asm_lexer.c" ] && [ -f "$d/gen/asm_parser.c" ] && [ -f "$d/gen/lexer.c" ] &&
        { echo "  v32sim: gen/ is committed, used as it is" >&2; return 0; } ;; esac
    # grammar sources unchanged since the OLD bootstrap -> reuse its gen/ (no flex/bison needed)
    if [ -n "$FROM" ] && [ -d "$OLD/src/$1/gen" ]; then
        same=1
        for f in $(cd "$OLD/src/$1/src" 2>/dev/null && ls *.y *.l 2>/dev/null); do
            cmp -s "$OLD/src/$1/src/$f" "$d/src/$f" || same=0
        done
        if [ "$same" = 1 ]; then mkdir -p "$d/gen"; cp "$OLD/src/$1/gen/"* "$d/gen/"; echo "  $1: grammar unchanged, reusing gen/" >&2; return 0; fi
    fi
    command -v flex >/dev/null && command -v bison >/dev/null || { echo "make-bootstrap: $1 needs flex and bison to make gen/ (not found)" >&2; exit 1; }
    mkdir -p "$d/gen"
    case $1 in
        v32sim) ( cd "$d/gen" && bison --defines=parser.h -o parser.c ../src/parser.y && flex -o lexer.c ../src/lexer.l &&
                  bison -p asm --defines=asm_parser.h -o asm_parser.c ../src/asm_parser.y && flex -P asm -o asm_lexer.c ../src/asm_lexer.l ) ;;
        v32as)  ( cd "$d/gen" && bison -d -o parser.tab.c ../src/parser.y && flex -o lexer.c ../src/lexer.l ) ;;
    esac
}
cutproj v32cc v32cc ./bin ./build ./.git ./obj
cutproj v32as v32as ./.git ./build ./bin
cutproj v32sim v32sim ./.git ./obj ./bin ./dist ./screenshots ./bios ./cart
cutproj ComputerSoftware ComputerSoftware ./SimplifiedEmulator ./DevelopmentTools/Runtime ./DesktopEmulator/Runtime ./DesktopEmulator/build \
    ./DesktopEmulator/Resources ./DesktopEmulator/ExternalLibraries ./DesktopEmulator/ExternalPrograms ./ExtendedDevTools ./.git './*.jpg' './*.png'
if have v32opt || { [ -n "$FROM" ] && [ -d "$OLD/src/v32opt" ]; }; then
    cutproj v32opt v32opt ./.git ./bin ./obj './*.o' './*.d' './src/*.o' './src/*.d' ./README.es.md ./README.fr.md ./man/*.es.1 ./man/*.fr.1 ./doc/es ./doc/fr
fi
gen v32as
gen v32sim
cp "$HERE/wav2vircon.py" "$B/tools/wav2vircon.py"
for p in "$B"/src/*; do echo "$(basename "$p")  $(find "$p" -type f | wc -l) files" >> "$B/MANIFEST.txt"; done
cat > "$B/README.md" <<'EOT'
# V32DOS bootstrap

Prerequisite sources for building and developing V32DOS / V32BIOS, slimmed (no binaries, no translated docs, no demos).
Attach this together with the latest `V32DOS-project.zip` at the start of a session, then (from the unpacked project):

    make bootstrap BOOT=/path/to/this-archive.tar.gz      # about 60 s: builds the toolchain into toolchain/
    . tools/env.sh                                         # toolchain/bin on PATH, V32DOS_BIOS ...
    make full && sh tests/run.sh                           # cart, 28 modules, V32BIOS; headless regression session

| src/ directory    | what it is                                              | used for |
|-------------------|---------------------------------------------------------|----------|
| v32cc/            | C compiler (stock Vircon32 C + ISO C), linker, ISO libc | compiles V32DOS, the modules, V32BIOS's C |
| v32as/            | assembler with preprocessor, `v32ld` linker; gen/ = flex/bison output | assembles everything; `-r` relocation list for v32mod |
| v32sim/           | debugger/simulator with v32kbd, text console, host disks; gen/ = committed flex/bison output | `tests/run.sh`, `tests/dev.py`, `tools/profile.py`, debugging with C-line maps (`-g`); its tools/ (golden runner, session driver) |
| ComputerSoftware/ | official DevelopmentTools + emulator core (ConsoleLogic) | `packrom`, `png2vircon`, headless `v32shot/v32peek/v32orun` (the stock-core tools: built by `src/v32sim/tools/oracle/build.sh`), StandardBios |
| v32opt/           | the assembly optimizer (`-O1/-O2/-O3/-Os`) | `make opt`, `make bios-opt` (optional) |

`tools/wav2vircon.py` stands in for `wav2vircon` where SDL2 is missing. `MANIFEST.txt` lists the archives this was cut from (sha256).
`V32SIM_HOME=/path/to/a/v32sim/checkout make bootstrap ...` uses a live checkout instead of the bundled v32sim/.
Not in here on purpose: v32cxx, built binaries (the toolchain is rebuilt every session), the GUI emulator, demos, v32io, v32nix.
Re-cut it with `tools/make-bootstrap.sh --from THIS.tar.gz DIR-WITH-THE-CHANGED-ZIPS` when an upstream project changes.
EOT
tar -czf "$OUT" -C "$W" V32DOS-bootstrap
echo "wrote $OUT ($(du -h "$OUT" | cut -f1))"
