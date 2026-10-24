#!/bin/sh
# Make.sh -- build V32BIOS (the BIOS alone: no ROM volume refresh, no V32DOS kernel; `make` does the whole chain).
#
#   sh Make.sh        needs v32c++ (V32BIOS is C++), v32cc, v32as, png2vircon, wav2vircon, packrom in the PATH
#
#   v32c++ (C++ -> Vircon32 C)  ->  v32cc -b (C -> assembly)  ->  v32as -b (assembly -> VBIN)  ->  packrom
#
# V32BIOS.cpp is the one source that still needs v32c++: it uses C++ (classes, templates...). Once it is
# plain C the first step goes away. v32c++ writes the ROM definition (obj/V32BIOS.xml); v32cc only compiles.
#
# --no-signed-shift: v32c++ would turn a signed `>>` into a shift-and-xor sequence that assumes the stock compiler's
# LOGICAL shift; v32cc shifts signed values arithmetically itself (as C says), and would then get it wrong twice.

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

need_tool v32c++
need_tool v32cc
need_tool v32as
need_tool png2vircon
need_tool wav2vircon
need_tool packrom

mkdir -p bin obj

echo
echo Transpile to Vircon32 C
echo --------------------------
v32c++ -b --no-build-scripts --no-signed-shift -o obj/V32BIOS.c V32BIOS.cpp || abort_build

echo
echo Compile the C code
echo --------------------------
v32cc -b --null 0 -g -o obj/V32BIOS.asm obj/V32BIOS.c || abort_build

echo
echo Assemble the ASM code
echo --------------------------
( cd obj && v32as -b -g --map V32BIOS.asm.debug -o V32BIOS.vbin V32BIOS.asm ) || abort_build

echo
echo Convert the PNG textures
echo --------------------------
png2vircon assets/BiosTexture.png -o obj/BiosTexture.vtex || abort_build

echo
echo Convert the WAV sounds
echo --------------------------
wav2vircon assets/BiosSound.wav -o obj/BiosSound.vsnd || abort_build

echo
echo Pack the ROM
echo --------------------------
packrom obj/V32BIOS.xml -o bin/V32BIOS.v32 || abort_build

echo
echo BUILD SUCCESSFUL
