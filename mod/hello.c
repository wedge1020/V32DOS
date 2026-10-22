/* ****************************************************************************
 *  hello.c -- HELLO.COM, a loadable PROGRAM: the smallest example of a
 *  V32DOS module that is a command, and a template for writing one.
 *
 *  Build:  v32mod -p -o HELLO.COM mod/hello.c       (the Makefile does)
 *  Run:    HELLO any words        (found on PATH like every command)
 *
 *  The file is a .COM that begins with the module magic instead of a
 *  V32COM line; the shell (src/shell.c) loads it (src/loader.c), runs main()
 *  and frees it. Everything it uses of V32DOS is in the table `os`
 *  (mod/dosapi.h); there is no libc here.
 * ****************************************************************************/

#include "dosmod.h"

void main(void)
{
    int d;

    os->puts("Hello from a loadable program!\n");
    os->puts("Your arguments: [");
    os->puts(os->args);
    os->puts("]\n");
    for (d = 0; d < DOS_DEVICES; d++) {
        if (dfs_state[d] == DOS_ST_ABSENT)
            continue;
        os->puts("  ");
        os->puts(dfs_devname(d));
        if (dfs_state[d] == DOS_ST_READY)
            os->puts(" ready");
        else if (dfs_locked[d])
            os->puts(" locked");
        else
            os->puts(" not ready");
        os->putc('\n');
    }
}
