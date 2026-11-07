// trapdeep.c -- a program that NEVER arms the fault vector but has a deep stack: a 100-word local array fills the top of RAM, where TRAP_VECTOR
// is, with junk (7), and then divides by zero. The BIOS must show the error screen as it always did (without TRAP_KEY the junk is not a
// vector). Without the key check it called address 7 and halted. Check with bios/tests/trapvec.sh.
#include "video.h"
#include "time.h"

int zero;

void deep (void)
{
    int [100] buf;
    int i;

    for (i = 0; i < 100; i = i + 1)
    {
        buf[i] = 7;
    }
    zero = 5 / zero;
}

void main (void)
{
    deep ();
    end_frame ();
}
