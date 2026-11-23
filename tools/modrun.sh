#!/bin/sh
# tools/modrun.sh COMMAND [ARG...] -- run COMMAND (bin/v32mod ...) and show the summary line it prints for a module as a table row
#
#   obj/mod/SPACESAVE.SYS: driver, 6033 image words, 6773 data words, 362 code + 166 data relocations, 26280 bytes
#   becomes
#     SPACESAVE.SYS  drv    6033+6773 w    362+166 rel    26280 B
#
# (image words + data words, code + data relocations, file size; drv = driver, prg = program, boot = boot image).
# Anything else COMMAND prints (stdout or stderr) is passed through unchanged, and so is the exit status. With
# V32DOS_VERBOSE set (make V=1) the command's own output is left alone.
[ -z "${V32DOS_VERBOSE:-}" ] || exec "$@"
. "$(dirname "$0")/cols.sh"
T=$(mktemp "${TMPDIR:-/tmp}/modrun.XXXXXX") || exit 2
trap 'rm -f "$T"' EXIT
"$@" > "$T"          # stderr goes straight through; the exit status is the command's (no pipe in the way)
st=$?
awk -v w="$V32DOS_COLS" '
/^[^ ].*: (driver|program|boot image), [0-9]+ image words, [0-9]+ data words, [0-9]+ code \+ [0-9]+ data relocations, [0-9]+ bytes$/ {
    i = index($0, ": "); name = substr($0, 1, i - 1); n = split(substr($0, i + 2), p, ", ")
    sub(/.*\//, "", name)
    kind = p[1]; sub(/driver/, "drv", kind); sub(/program/, "prg", kind); sub(/boot image/, "boot", kind)
    split(p[4], c, " ")
    line = sprintf("  %-13s %-4s %12s w %10s rel %7d B", name, kind, (p[2] + 0) "+" (p[3] + 0), (c[1] + 0) "+" (c[4] + 0), p[5] + 0)
    if (length(line) > w) line = substr(line, 1, w - 3) "..."
    print line; next
}
{ print }' "$T"
exit $st
