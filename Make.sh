#!/bin/sh
# Make.sh -- build the V32DOS cartridge without make:  v32cc -> v32as -> packrom.
#
#   sh Make.sh            needs v32cc, v32as, packrom and wav2vircon in the PATH
#
# V32DOS is one translation unit in C. v32cc --hosted supplies the terminal (<v32term.h>), printf, malloc and the on-screen
# keyboard from its own libc (see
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

mkdir -p bin obj

echo
echo Compile the C code
echo --------------------------
XEXT=; v32cc --help 2>&1 | grep -q -e --no-build-scripts && XEXT=--no-build-scripts
v32as --help 2>&1 | grep -q -e --rom-xml || { echo "ERROR: v32as has no --rom-xml (20261109 or later is needed for the ROM definition)"; abort_build; }
v32cc --null 0 --hosted -I . -g $XEXT -o obj/V32DOS.asm V32DOS.c || abort_build

echo
echo Assemble the ASM code
echo --------------------------
# assets/resources.inc is the last source: %title, %version and %sound lines for --rom-xml (obj/V32DOS.xml)
( cd obj && v32as -g --map V32DOS.asm.debug --rom-xml V32DOS.xml -o V32DOS.vbin V32DOS.asm ../assets/resources.inc ) || abort_build

echo
echo Pack the ROM \(and convert the sounds\)
echo --------------------------
sh tools/mkrom.sh obj/V32DOS.xml bin/V32DOS.v32 assets/resources.inc || abort_build

echo
echo BUILD SUCCESSFUL
