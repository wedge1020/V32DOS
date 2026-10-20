////////////////////////////////////////////////////////////////////////////////////////
//
// memtest.cpp - the memory test. See memtest.hpp.
//
////////////////////////////////////////////////////////////////////////////////////////

void MemTest::init (int test_mode)
{
    mode           = test_mode;
    state          = MT_RUNNING;
    low_done       = FALSE;
    next_block     = 0;
    high_done      = FALSE;
    fail_address   = 0;
    fail_expected  = 0;
    fail_found     = 0;
    blocks         = (RAM_WORDS - MEMTEST_LOW_RESERVED - MEMTEST_HIGH_RESERVED) / MEMTEST_BLOCK;
}

void MemTest::fail (int address, int expected, int found)
{
    state          = MT_FAILED;
    fail_address   = address;
    fail_expected  = expected;
    fail_found     = found;
}

void MemTest::skip (void)
{
    if (state     == MT_RUNNING)
    {
        state      = MT_SKIPPED;
    }
}

int MemTest::kw (void)
{
    int  done      = 0;

    if (state     == MT_DONE)
    {
        return RAM_KWORDS;
    }
    if (state     == MT_SKIPPED)
    {
        return RAM_KWORDS;
    }

    if (low_done)
    {
        done       = done + (MEMTEST_LOW_RESERVED / 1024);
    }
    done           = done + (next_block * (MEMTEST_BLOCK / 1024));
    if (high_done)
    {
        done       = done + (MEMTEST_HIGH_RESERVED / 1024);
    }
    return done;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// test_window(): test the words from `first` to `last` WITHOUT changing them: each word
// is saved, written with 0x55555555 and 0xAAAAAAAA (and read back each time) and put
// back. Returns FALSE (after recording the failure) when a word does not read back.
//
// Nothing else runs while it does, so a word that is part of the stack (or of this
// function's own frame, which is why the caller keeps this function's frame out of the
// range) holds its pattern for a few instructions only.
//
int MemTest::test_window (int *first, int *last)
{
    int  *word     = first;
    int   saved    = 0;
    int   found    = 0;

    while (word   <= last)
    {
        saved      = *word;

        *word      = 0x55555555;
        found      = *word;
        if (found != 0x55555555)
        {
            *word  = saved;
            fail ((int) word, 0x55555555, found);
            return FALSE;
        }

        *word      = 0xAAAAAAAA;
        found      = *word;
        if (found != 0xAAAAAAAA)
        {
            *word  = saved;
            fail ((int) word, 0xAAAAAAAA, found);
            return FALSE;
        }

        *word      = saved;
        word       = word + 1;
    }

    return TRUE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// test_block(): one block, destroyed. `pattern_a` and `pattern_b` are blocks that hold
// 0x55555555 and 0xAAAAAAAA throughout, to compare with. Returns FALSE (after recording
// the failure) when anything is wrong.
//
int MemTest::test_block (int *block, int *pattern_a, int *pattern_b)
{
    int   index    = 0;
    int   expect   = 0;
    int   address  = (int) block;

    // all 0x55555555
    memset (block, 0x55555555, MEMTEST_BLOCK);

#ifdef MEMTEST_FAULT_AT
    // pretend one bit of one word is stuck
    if ((address <= MEMTEST_FAULT_AT) &&
        (MEMTEST_FAULT_AT < (address + MEMTEST_BLOCK)))
    {
        block[MEMTEST_FAULT_AT - address] = block[MEMTEST_FAULT_AT - address] ^ 0x00000400;
    }
#endif

    if (memcmp (block, pattern_a, MEMTEST_BLOCK) != 0)
    {
        for (index = 0; index < MEMTEST_BLOCK; index = index + 1)
        {
            if (block[index] != 0x55555555)
            {
                fail (address + index, 0x55555555, block[index]);
                return FALSE;
            }
        }
    }

    // all 0xAAAAAAAA
    memset (block, 0xAAAAAAAA, MEMTEST_BLOCK);
    if (memcmp (block, pattern_b, MEMTEST_BLOCK) != 0)
    {
        for (index = 0; index < MEMTEST_BLOCK; index = index + 1)
        {
            if (block[index] != 0xAAAAAAAA)
            {
                fail (address + index, 0xAAAAAAAA, block[index]);
                return FALSE;
            }
        }
    }

    // every eighth word holds its own address
    if (mode      == MEMTEST_FULL)
    {
        for (index = 0; index < MEMTEST_BLOCK; index = index + 8)
        {
            block[index] = address + index;
        }
        for (index = 0; index < MEMTEST_BLOCK; index = index + 8)
        {
            expect = address + index;
            if (block[index] != expect)
            {
                fail (address + index, expect, block[index]);
                return FALSE;
            }
        }
    }

    // cleared, so RAM is zero when the cartridge starts: the first word must be zero
    // and every other word must equal the one before it
    memset (block, 0, MEMTEST_BLOCK);
    if ((block[0] != 0) ||
        (memcmp (block, block + 1, MEMTEST_BLOCK - 1) != 0))
    {
        for (index = 0; index < MEMTEST_BLOCK; index = index + 1)
        {
            if (block[index] != 0)
            {
                fail (address + index, 0, block[index]);
                return FALSE;
            }
        }
    }

    return TRUE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// step(): a frame's worth of testing
//
void MemTest::step (void)
{
    int   pattern_a[MEMTEST_BLOCK];
    int   pattern_b[MEMTEST_BLOCK];
    int   stack     = 0;
    int   quota     = MEMTEST_QUICK_BLOCKS;
    int  *block     = 0;
    int  *first     = 0;
    int  *last      = 0;

    if (state      != MT_RUNNING)
    {
        return;
    }

    memset (pattern_a, 0x55555555, MEMTEST_BLOCK);
    memset (pattern_b, 0xAAAAAAAA, MEMTEST_BLOCK);

    // the bottom window comes first
    if (low_done   == FALSE)
    {
        first       = (int *) ADDR_RAM_FIRST;
        last        = (int *) (ADDR_RAM_FIRST + MEMTEST_LOW_RESERVED - 1);
        if (test_window (first, last) == FALSE)
        {
            return;
        }
        low_done    = TRUE;
    }

    // then the blocks, until the frame's budget (or quota) is used
    while ((next_block < blocks) &&
           (state     == MT_RUNNING))
    {
        if (mode      == MEMTEST_FULL)
        {
            if (get_cycle_counter () >= MEMTEST_FRAME_BUDGET)
            {
                return;
            }
        }
        else
        {
            if (quota == 0)
            {
                return;
            }
            quota   = quota - 1;
        }

        block       = (int *) (ADDR_RAM_FIRST + MEMTEST_LOW_RESERVED + (next_block * MEMTEST_BLOCK));
        if (test_block (block, pattern_a, pattern_b) == FALSE)
        {
            return;
        }
        next_block  = next_block + 1;
    }

    if (state      != MT_RUNNING)
    {
        return;
    }

    // last, the top window: all of it that lies below the stack (the stack pointer, less a
    // margin that covers this function's frame and the ones it calls)
    asm
    {
        "MOV {stack}, SP"
    }
    first           = (int *) (ADDR_RAM_LAST + 1 - MEMTEST_HIGH_RESERVED);
    last            = (int *) (stack - 256);
    if (last        > first)
    {
        if (test_window (first, last) == FALSE)
        {
            return;
        }
    }

    high_done       = TRUE;
    state           = MT_DONE;
}
