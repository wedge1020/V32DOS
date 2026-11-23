# tools/cols.sh -- source it (. tools/cols.sh): the width status lines have to fit, and `fit` to make them.
#
#   V32DOS_COLS     the width: `tput cols` when stdout is a terminal, else 80; never more than 80 (and never under 40).
#                   Exported, so the scripts a script starts agree; set it yourself to force a width.
#   fit TEXT...     print TEXT as one line, cut to V32DOS_COLS columns with `...` at the end when it is longer.
#   fitcols         the same as a filter: every line of stdin (for the status lines of a pipeline).
#
# Status lines only: failure details (diffs, logs, compiler diagnostics) are never cut. POSIX sh and awk (BSD ones too).
if [ -z "${V32DOS_COLS:-}" ]; then
    V32DOS_COLS=80
    if [ -t 1 ]; then
        _c=$(tput cols 2>/dev/null)
        case $_c in
            ''|*[!0-9]*) ;;
            *) if [ "$_c" -lt 40 ]; then V32DOS_COLS=40; elif [ "$_c" -lt 80 ]; then V32DOS_COLS=$_c; fi ;;
        esac
    fi
fi
export V32DOS_COLS
fitcols() { awk -v w="$V32DOS_COLS" '{ if (length($0) > w) print substr($0, 1, w - 3) "..."; else print }'; }
fit() { printf '%s\n' "$*" | fitcols; }
