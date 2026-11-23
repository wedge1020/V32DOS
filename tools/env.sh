# tools/env.sh -- source this: puts the V32DOS toolchain (toolchain/, built by tools/bootstrap.sh) on PATH.
#   . tools/env.sh
# Override with V32DOS_TOOLCHAIN=/some/prefix if you already have one.  /opt/flex/bin is added when present.
_here=$(cd "$(dirname "${BASH_SOURCE:-$0}")/.." && pwd)
export V32DOS_ROOT="$_here"
export V32DOS_TOOLCHAIN="${V32DOS_TOOLCHAIN:-$_here/toolchain}"
export PATH="$V32DOS_TOOLCHAIN/bin:$PATH"
[ -d /opt/flex/bin ] && export PATH="/opt/flex/bin:$PATH"
# v32sim: the bundled one (toolchain/v32sim -> src/v32sim, or the V32SIM_HOME checkout it was built from); tools/simtools.sh finds its tools/.
# V32SIM_HOME, when you set it, wins (an optional live checkout).
[ -n "${V32DOS_BIOS:-}" ] || [ ! -f "$V32DOS_TOOLCHAIN/bin/StandardBios.v32" ] ||
    export V32DOS_BIOS="$V32DOS_TOOLCHAIN/bin/StandardBios.v32"   # else tools/findbios.sh looks elsewhere (the emulator)
