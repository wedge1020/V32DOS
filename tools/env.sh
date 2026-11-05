# tools/env.sh -- source this: puts the V32DOS toolchain (toolchain/, built by tools/bootstrap.sh) on PATH.
#   . tools/env.sh
# Override with V32DOS_TOOLCHAIN=/some/prefix if you already have one.  /opt/flex/bin is added when present.
_here=$(cd "$(dirname "${BASH_SOURCE:-$0}")/.." && pwd)
export V32DOS_ROOT="$_here"
export V32DOS_TOOLCHAIN="${V32DOS_TOOLCHAIN:-$_here/toolchain}"
export PATH="$V32DOS_TOOLCHAIN/bin:$PATH"
[ -d /opt/flex/bin ] && export PATH="/opt/flex/bin:$PATH"
export V32SIM_HOME="${V32SIM_HOME:-$V32DOS_TOOLCHAIN/src/v32sim}"   # tests/run.sh and tools/profile.py use its tools/
export V32CXX_LIBC="${V32CXX_LIBC:-$V32DOS_TOOLCHAIN/libc}"
export V32DOS_BIOS="${V32DOS_BIOS:-$V32DOS_TOOLCHAIN/bin/StandardBios.v32}"
