#!/bin/sh
# tools/simtools.sh -- print the directory of v32sim's helper tools (v32sim-session.py, v32sim-golden.sh,
# v32sim-addrprof.py ...), which tests/run.sh, tests/fragsim.sh, tests/diag.sh, tests/ccdiff.sh, tests/vasdiff.sh and
# tools/profile.py use. Exit 1 (and print nothing) when there is none. Looked for, in this order:
#
#   $V32SIM_HOME/tools                          a v32sim checkout named by hand (optional override)
#   toolchain/v32sim/tools                      the v32sim tools/bootstrap.sh built from: the archive's src/v32sim, or V32SIM_HOME of that run
#   the checkout the v32sim binary is in        bin/v32sim, or a symlink to it (e.g. /usr/local/bin/v32sim -> ~/src/v32sim/bin/v32sim)
#   PREFIX/Vircon32/v32tools/v32sim/tools       `make sysinstall` (PREFIX: where the binary is, ../; then /usr/local)
#   ~/.local/lib/v32sim/tools                   `make install`
#   PREFIX/share/v32sim/tools, ~/share/v32sim/tools   where a v32sim before the v32tools layout installed them
#   beside v32sim-session.py in the PATH
#   toolchain/src/v32sim/tools                  (the bundled copy, when toolchain/v32sim is missing)
cd "$(dirname "$0")/.." || exit 1
SIM=${V32SIM:-$(command -v v32sim 2>/dev/null)}
REAL=$SIM
n=0
while [ -n "$REAL" ] && [ -L "$REAL" ] && [ $n -lt 16 ]; do
    l=$(readlink "$REAL")
    case $l in /*) REAL=$l ;; *) REAL=$(dirname "$REAL")/$l ;; esac
    n=$((n + 1))
done
PYS=$(command -v v32sim-session.py 2>/dev/null)
B=${SIM:+$(dirname "$SIM")}
R=${REAL:+$(dirname "$REAL")}
for d in "${V32SIM_HOME:+$V32SIM_HOME/tools}" "${V32DOS_TOOLCHAIN:-toolchain}/v32sim/tools" "${R:+$R/../tools}" "${R:+$R/tools}" "${B:+$B/../tools}" \
         "${B:+$B/../Vircon32/v32tools/v32sim/tools}" /usr/local/Vircon32/v32tools/v32sim/tools \
         "${HOME:+$HOME/.local/lib/v32sim/tools}" "${B:+$B/../share/v32sim/tools}" "${HOME:+$HOME/share/v32sim/tools}" \
         "${PYS:+$(dirname "$PYS")}" toolchain/src/v32sim/tools; do
    if [ -n "$d" ] && [ -f "$d/v32sim-session.py" ]; then
        (cd "$d" && pwd)
        exit 0
    fi
done
exit 1
