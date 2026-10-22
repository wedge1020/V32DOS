////////////////////////////////////////////////////////////////////////////////////////
//
// romvol.cpp - the BIOS's ROM volume
//
// A V32DOS volume (read-only, word-addressed, the files of romvol/) that is part of the
// BIOS ROM. V32DOS mounts it as B: (BIOS:). inc/romvol.inc is made by tools/mkromvol.sh:
//
//   word 0 "V32R" (0x52323356)   1 version (2)   2 words of volume that follow   3 kernel (zero as built)
//   4 TONE cell start   5 its loop end (V32BIOS's sound)   6, 7 zero   then the volume
//   words 8 ...                  the volume from its first word; what lies beyond the
//                                last word stored reads as zero
//
// How a program finds it: boot_handoff() leaves the volume's address (0x10xxxxxx) in
// the last word of RAM, 0x003FFFFF, which no stack ever writes (a push lowers SP first,
// and the stack starts there). A program that wants the volume reads that word before it
// does anything else; 0, or anything not in the BIOS's 0x10000000-0x100FFFFF, means there
// is none (another BIOS, or a cartridge that has used its stack to the top).
//
// The data is words in the code stream, the only way to put raw words in ROM (a global
// array would be built in RAM, which the memory test wipes).
//
////////////////////////////////////////////////////////////////////////////////////////

// romvol_address() returns the volume's address: its asm block loads it into R0 (the
// function's result), jumps over the data, and the volume sits in the code stream between.
// The data lines are in inc/romvol.inc (generated), included right inside the asm block; and
// the compiler drops a function that nothing calls, so the data cannot be a function of its own.
int romvol_address (void)
{
    asm
    {
        "mov R0, __romvol_data"
        "jmp __romvol_end"
        "__romvol_data:"
#include "inc/romvol.inc"
        "__romvol_end:"
    }
}

// romvol_kernel(): the entry address of the V32DOS kernel linked into this BIOS (the BIOS:
// boot device), or 0 when there is none. Word 3 of the volume's header holds it; it is
// zero as built, and tools/embedkernel.sh sets it when it links the kernel in after the
// BIOS code.
int romvol_kernel (void)
{
    int  *volume = (int *) romvol_address ();

    return volume[3];
}
