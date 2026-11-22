/* objutil.c -- the library half of the separate-compilation sample (with OBJMAIN.C):
 *     CC -c OBJUTIL.C            writes OBJUTIL.V32O
 *     CC OBJMAIN.C OBJUTIL.V32O  links it into OBJMAIN.COM */
#include "dosmod.h"
#include <string.h>

int counter;                    /* a global of this unit, used from the other one */

int twice(int x)
{
    counter++;
    return x * 2;
}

void shout(char *s, char *out)
{
    int i;

    for (i = 0; s[i]; i++)
        out[i] = (s[i] >= 'a' && s[i] <= 'z') ? s[i] - 32 : s[i];
    out[i] = '\0';
}
