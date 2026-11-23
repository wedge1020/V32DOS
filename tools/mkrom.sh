#!/bin/sh
# mkrom.sh -- pack a ROM from the definition v32cc writes (--rom-xml).
#
#   sh tools/mkrom.sh ROM.xml OUT.v32 RESOURCES.inc
#       ROM.xml was written by `v32as --rom-xml` from RESOURCES.inc (%title, %version, %texture, %sound): it already names the
#       converted files (x.vtex, x.vsnd beside it), so this only converts each .png / .wav RESOURCES.inc lists, into the
#       definition's directory, and packs. Nothing in the definition is rewritten. (v32as 20261109 and later.)
#
#   sh tools/mkrom.sh ROM.xml OUT.v32            the older way, for a definition written by `v32cc --rom-xml` (examples/bootsim.c):
#                                                 (run in the project directory: the .wav/.png paths
#                                                 in ROM.xml are the ones written in #sound / #texture)
#
# (v32cc's default xml already names x.vtex / x.vsnd beside the definition, without the source's directory: pass
# --rom-xml-ext to v32cc, which keeps the directory, and this finds the .png / .wav next to the named file.)
# `packrom` wants converted resources (.vsnd, .vtex) and paths relative to the definition, while v32cc
# writes the files exactly as the source names them (assets/tone.wav). This converts every .wav with
# wav2vircon and every .png with png2vircon into the definition's directory, writes ROM.pack.xml with
# the converted names (the binary, ROM.vbin, is already beside the definition), and runs packrom.
# (sed -E, not \| in a basic regular expression: the BSD sed of macOS does not know \|, and the loop below would see no resource at all)
set -e
. "$(dirname "$0")/cols.sh"
XML=${1:?usage: mkrom.sh ROM.xml OUT.v32}
OUT=${2:?usage: mkrom.sh ROM.xml OUT.v32 [RESOURCES.inc]}
DIR=$(dirname "$XML")
RES=${3:-}
if [ -n "$RES" ]; then
    [ -f "$RES" ] || { echo "mkrom: $RES not found" >&2; exit 1; }
    RDIR=$(dirname "$RES"); seen=" "
    # the paths are relative to RESOURCES.inc (as v32as reads them); the converted file is named like v32as names it: the base name
    # with .vtex / .vsnd beside the definition, so two resources with the same base name are refused
    for f in $(sed -n -E 's/^%(texture|sound)[[:space:]]+([A-Za-z_][A-Za-z_0-9]*[[:space:]]+)?"([^"]*)".*/\3/p' "$RES"); do
        base=$(basename "$f"); stem=${base%.*}
        case "$f" in
            *.wav|*.WAV) conv=wav2vircon; ext=vsnd ;;
            *.png|*.PNG) conv=png2vircon; ext=vtex ;;
            *) continue ;;                            # already converted: v32as names it as written
        esac
        case "$seen" in *" $stem.$ext "*) echo "mkrom: two resources are called $stem.$ext" >&2; exit 1 ;; esac
        seen="$seen$stem.$ext "
        command -v $conv >/dev/null 2>&1 || { echo "mkrom: $conv is needed for $f but was not found in PATH" >&2; exit 1; }
        [ -f "$RDIR/$f" ] || { echo "mkrom: $RDIR/$f (named by $RES) not found" >&2; exit 1; }
        $conv "$RDIR/$f" -o "$DIR/$stem.$ext" >/dev/null || exit 1
    done
    packrom "$XML" -o "$OUT" >/dev/null
    fit "  PACK    $OUT ($(wc -c < "$OUT" | tr -d ' ') bytes)"
    exit 0
fi
PACK="${XML%.xml}.pack.xml"
sed_script=$(mktemp); trap 'rm -f "$sed_script"' EXIT
: > "$sed_script"
for f in $(sed -n -E 's/.*<(sound|texture) path="([^"]*)".*/\2/p' "$XML"); do
    orig=$f; base=$(basename "$f"); stem=${base%.*}
    case "$f" in
        *.wav|*.WAV) conv=wav2vircon; ext=vsnd ;;
        *.png|*.PNG) conv=png2vircon; ext=vtex ;;
        # v32cc --rom-xml-ext (2026-10-25): the source's own path with the converted extension: convert the sibling source
        *.vsnd) conv=wav2vircon; ext=vsnd; f="${f%.vsnd}.wav" ;;
        *.vtex) conv=png2vircon; ext=vtex; f="${f%.vtex}.png" ;;
        *)           continue ;;                      # already converted (v32cc's default xml names x.vsnd beside the xml)
    esac
    command -v $conv >/dev/null 2>&1 || { echo "mkrom: $conv is needed for $f but was not found in PATH" >&2; exit 1; }
    [ -f "$f" ] || { echo "mkrom: $f (named by $XML) not found; run from the project directory" >&2; exit 1; }
    $conv "$f" -o "$DIR/$stem.$ext" >/dev/null
    case "$orig" in *.vsnd|*.vtex) printf 's|path="%s"|path="%s.%s"|\n' "$orig" "$stem" "$ext" ;; *) printf 's|path="%s"|path="%s.%s"|\n' "$f" "$stem" "$ext" ;; esac >> "$sed_script"
done
sed -f "$sed_script" "$XML" > "$PACK"
packrom "$PACK" -o "$OUT" >/dev/null
fit "  PACK    $OUT ($(wc -c < "$OUT" | tr -d ' ') bytes)"
