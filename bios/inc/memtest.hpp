#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// memtest.hpp - the memory test (RAM: 4096 kW, 0x00000000 - 0x003FFFFF)
//
// The test is run a little each frame by POST: step() tests blocks of MEMTEST_BLOCK
// words until the frame's cycle budget is used, and the count it has reached (kW()) is
// shown by POST. It can be skipped at any time (skip()) and it can fail.
//
// What is tested, and how:
//
//   - the bottom 1 kW and the top 4 kW of RAM hold the BIOS's own working storage (the
//     compiler's globals; the stack and the BIOS object). They are tested WORD BY WORD
//     without destroying them (the word is saved, patterns are written and read back,
//     the word is restored), except for the words the BIOS is using this very moment,
//     which, as on a PC, are not touched.
//   - everything between is tested in blocks of 1 kW: 0x55555555 then 0xAAAAAAAA are
//     written to the whole block and compared with a pattern buffer; in FULL mode every
//     fourth word is also written with its own address and checked (finding address
//     lines that are stuck or shorted); and the block is cleared to zero, so that RAM is
//     zero when the cartridge starts.
//
// The block operations (SETS and CMPS) cost one CPU cycle each however long the block
// is, so the QUICK test, which has nothing but those, is paced by MEMTEST_QUICK_BLOCKS.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  MT_RUNNING              0
#define  MT_DONE                 1
#define  MT_SKIPPED              2
#define  MT_FAILED               3

class MemTest
{
    public:
        int   mode;             // MEMTEST_FULL or MEMTEST_QUICK
        int   state;            // MT_*
        int   low_done;         // the bottom window has been tested
        int   next_block;       // the next block to test
        int   blocks;           // how many blocks there are
        int   high_done;        // the top window has been tested

        // what failed
        int   fail_address;
        int   fail_expected;
        int   fail_found;

        void  init     (int test_mode);
        void  step     (void);                  // a frame's worth
        void  skip     (void);
        int   kw       (void);                  // kilowords tested so far (0-4096)

    private:
        int   test_block  (int *block, int *pattern_a, int *pattern_b);
        int   test_window (int *first, int *last);
        void  fail        (int address, int expected, int found);
};
