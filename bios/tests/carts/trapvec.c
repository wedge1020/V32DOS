// trapvec.c -- the fault vector (docs/BOOT.md): the cartridge arms TRAP_VECTOR (and TRAP_KEY), divides by zero, and the BIOS calls the handler
// instead of showing the error screen. The handler's result is where the program goes on. Check with bios/tests/trapvec.sh: hit = 1,
// code = 6, cap = 0x4E495803, after = 1.
#include "video.h"
#include "time.h"

int zero;
int hit;
int code;
int cap;
int after;

void resume (void)
{
    after = 1;
    while (1)
    {
        end_frame ();
    }
}

int handler (void)
{
    hit  = hit + 1;
    code = *(int *) 0x003FFFF0;
    return (int) resume;
}

void main (void)
{
    cap = *(int *) 0x003FFFC0;
    *(int *) 0x003FFFED = 0;                    // 0: the BIOS's scratch stack
    *(int *) 0x003FFFEC = (int) handler ^ 0x4E495846;   // the key: the vector counts only with it
    *(int *) 0x003FFFEE = (int) handler;
    zero = 5 / zero;
    end_frame ();
}
