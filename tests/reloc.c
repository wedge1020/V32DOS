/* ****************************************************************************
 *  reloc.c -- a test module for tests/asmdiff.sh: every kind of address word a
 *  module can hold, so that ASM's relocations are checked against v32mod's.
 *  Initialised pointer tables (to data and to code), function pointers, a dense
 *  switch (a jump table), string literals and static data. Only dosmod.h.
 * ****************************************************************************/

#include "dosmod.h"

static int counter = 7;                 /* static data, initialised */
static int table[8] = { 1, 2, 3, 5, 8, 13, 21, 34 };
static int scratch[16];                 /* static data, zero */
static int *ptrs[3] = { &counter, &table[4], &scratch[2] };     /* pointers to data */
static char *names[4] = { "zero", "one", "two", "three" };     /* pointers to literals */

static int twice(int x) { return x * 2; }
static int square(int x) { return x * x; }
static int negate(int x) { return -x; }

typedef int (*fn)(int);
static fn ops[3] = { twice, square, negate };                   /* pointers to code */

struct entry {
    char *name;
    fn    f;
    int  *where;
};
static struct entry entries[2] = {
    { "twice", twice, &table[1] },
    { "square", square, &counter },
};

static int pick(int k)                  /* a dense switch: a jump table */
{
    switch (k) {
    case 0: return 10;
    case 1: return 11;
    case 2: return 12;
    case 3: return 13;
    case 4: return 14;
    case 5: return 15;
    case 6: return 16;
    case 7: return 17;
    default: return -1;
    }
}

void main(void)
{
    int i, sum = 0;
    fn f = negate;

    for (i = 0; i < 3; i++)
        sum += ops[i](*ptrs[i] + 1);
    for (i = 0; i < 9; i++)
        sum += pick(i);
    for (i = 0; i < 2; i++) {
        os->puts(entries[i].name);
        os->putc(' ');
        sum += entries[i].f(*entries[i].where);
    }
    scratch[3] = f(sum);
    os->puts(names[counter & 3]);
    os->putc(' ');
    os->putd(sum + scratch[3] + table[7]);
    os->putc('\n');
}
