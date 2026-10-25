#!/bin/sh
# Make.sh -- build the V32DOS cartridge without make:  v32cc -> v32as -> packrom.
#
#   sh Make.sh            needs v32cc, v32as, packrom and wav2vircon in the PATH
#
# V32DOS is one translation unit in C. It includes <v32libc.c> (the terminal, printf, malloc, the on-screen
# keyboard) from v32cxx's libc directory: V32CXX_LIBC names it (or the toolchain from `make bootstrap`: see
# tools/env.sh). The modules in mod/modfiles.h come with the sources; `make mods` rebuilds them.

abort_build()
{
    echo
    echo BUILD FAILED
    exit 1
}

need_tool()
{
    command -v "$1" >/dev/null 2>&1 || { echo "ERROR: $1 is needed to build, but was not found in PATH"; abort_build; }
}

need_tool v32cc
need_tool v32as
need_tool packrom
need_tool wav2vircon

LIBC=${V32CXX_LIBC:-}
[ -z "$LIBC" ] && [ -n "$V32DOS_TOOLCHAIN" ] && LIBC=$V32DOS_TOOLCHAIN/src/v32cxx/libc
[ -z "$LIBC" ] && [ -d ../v32cxx/libc ] && LIBC=../v32cxx/libc
[ -f "$LIBC/v32libc.c" ] || { echo "ERROR: v32libc.c not found: set V32CXX_LIBC to v32cxx's libc directory"; abort_build; }

mkdir -p bin obj

echo
echo Compile the C code
echo --------------------------
XEXT=; v32cc --help 2>&1 | grep -q -e --rom-xml-ext && XEXT=--rom-xml-ext
v32cc --help 2>&1 | grep -q -e --no-build-scripts && XEXT="$XEXT --no-build-scripts"
v32cc --null 0 -I . -I "$LIBC" -g $XEXT --rom-xml obj/v32dos.xml -o obj/v32dos.asm v32dos.c || abort_build

echo
echo Assemble the ASM code
echo --------------------------
( cd obj && v32as -g --map v32dos.asm.debug -o v32dos.vbin v32dos.asm ) || abort_build

echo
echo Pack the ROM \(and convert the sounds\)
echo --------------------------
sh tools/mkrom.sh obj/v32dos.xml bin/v32dos.v32 || abort_build

echo
echo BUILD SUCCESSFUL
