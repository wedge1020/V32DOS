# tools/env.sh -- source this: puts the V32DOS toolchain (toolchain/, built by tools/bootstrap.sh) on PATH.
#   . tools/env.sh
# Override with V32DOS_TOOLCHAIN=/some/prefix if you already have one.  /opt/flex/bin is added when present.
_here=$(cd "$(dirname "${BASH_SOURCE:-$0}")/.." && pwd)
export V32DOS_ROOT="$_here"
export V32DOS_TOOLCHAIN="${V32DOS_TOOLCHAIN:-$_here/toolchain}"
export PATH="$V32DOS_TOOLCHAIN/bin:$PATH"
[ -d /opt/flex/bin ] && export PATH="/opt/flex/bin:$PATH"
# v32sim is a checkout of its own (tools/bootstrap.sh builds it from there): V32SIM_HOME, or ../v32sim beside this project
[ -n "${V32SIM_HOME:-}" ] || [ ! -d "$_here/../v32sim/tools" ] || export V32SIM_HOME=$(cd "$_here/../v32sim" && pwd)
# (tools/simtools.sh says where else v32sim's tools/ are looked for)
[ -n "${V32DOS_BIOS:-}" ] || [ ! -f "$V32DOS_TOOLCHAIN/bin/StandardBios.v32" ] ||
    export V32DOS_BIOS="$V32DOS_TOOLCHAIN/bin/StandardBios.v32"   # else tools/findbios.sh looks elsewhere (the emulator)
