#!/bin/sh
# tools/say.sh LABEL TEXT... -- one short build-status line, kbuild style:  "  CC      mod/defrag.c"
# What the Makefiles print instead of the full command (make V=1, or V32DOS_VERBOSE=1 in the environment, shows the full
# command lines as before and this prints nothing). The line is cut to the terminal width (tools/cols.sh).
[ -z "${V32DOS_VERBOSE:-}" ] || exit 0
. "$(dirname "$0")/cols.sh"
l=$1; shift
printf '  %-7s %s\n' "$l" "$*" | fitcols
