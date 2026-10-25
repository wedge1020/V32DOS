#!/bin/sh
# Make.sh -- build V32BIOS (the BIOS alone: no ROM volume refresh, no V32DOS kernel; `make` does the whole chain).
#
#   sh Make.sh        needs v32cc, v32as, png2vircon, wav2vircon, packrom in the PATH
#
#   v32cc -b (C -> assembly)  ->  v32as -b (assembly -> VBIN)  ->  packrom
#
# V32BIOS is plain C. (It used to be C++ and went through v32c++ first; the old sources are in ../attic.) v32cc writes the ROM
# definition (obj/V32BIOS.xml) with the unconverted file names; the sed below points it at the converted ones.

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
need_tool png2vircon
need_tool wav2vircon
need_tool packrom

mkdir -p bin obj

echo
echo Compile the C code
echo --------------------------
NOBS=; v32cc --help 2>&1 | grep -q -e --no-build-scripts && NOBS=--no-build-scripts
v32cc -b --null 0 -g -I . $NOBS --rom-xml obj/V32BIOS.xml -o obj/V32BIOS.asm V32BIOS.c || abort_build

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
sed -e 's|assets/\([^"]*\)\.png|\1.vtex|' -e 's|assets/\([^"]*\)\.wav|\1.vsnd|' obj/V32BIOS.xml > obj/V32BIOS.pack.xml || abort_build
packrom obj/V32BIOS.pack.xml -o bin/V32BIOS.v32 || abort_build

echo
echo BUILD SUCCESSFUL
