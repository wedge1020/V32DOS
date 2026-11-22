/* objmain.c -- the main half of the separate-compilation sample (with OBJUTIL.C): see there. */
#include "dosmod.h"

extern int counter;
int twice(int x);
void shout(char *s, char *out);

void main(void)
{
    char buf[40];

    shout("linked from an object", buf);
    os->puts(buf);
    os->putc('\n');
    os->putd(twice(twice(10)));
    os->putc(' ');
    os->putd(counter);
    os->putc('\n');
}
