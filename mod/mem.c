/* ****************************************************************************
 *  mem.c -- MEM: how the console's RAM is used, as a loadable PROGRAM
 *  (C:\DOS\MEM.COM). Needs API version 8 (heap_info).
 *
 *  RAM is 4M words. The SDK's allocator takes a region of it for the heap
 *  (the default is the second megaword); what is below holds the program's
 *  globals, what is above is the stack. RAM disks, open files and loaded
 *  modules all live in the heap.
 * ****************************************************************************/

#include "dosmod.h"

#define RAM_WORDS 4194304

static void line(char *label, int n, char *extra)
{
    char pad[40];
    char num[24];
    char col[16];

    os->ljust(pad, label, 28);
    os->comma_num(n, num);
    os->rjust(col, num, 11);
    os->puts(pad);
    os->puts(col);
    if (extra[0] != '\0') {
        os->puts("  ");
        os->puts(extra);
    }
    os->putc('\n');
}

void main(void)
{
    int start, end, used, freew, largest, d, heap, any;
    char num[24];
    char extra[40];
    char name[24];

    os->heap_info(&start, &end, &used, &freew, &largest);
    heap = end - start + 1;

    os->puts("\n");
    os->puts("Memory                            Words\n");
    os->puts("---------------------------------------\n");
    line("Total RAM", RAM_WORDS, "");
    line("Program and data", start, "(below the heap)");
    line("Heap", heap, "");
    line("  in use", used, "");
    line("  free", freew, "");
    line("  allocatable at once", largest, "");
    line("Stack", RAM_WORDS - (end + 1), "");

    any = 0;
    for (d = 0; d < DOS_DEVICES; d++) {
        if (!os->is_ram(d) || dfs_state[d] == DOS_ST_ABSENT)
            continue;
        if (!any) {
            os->puts("\nRAM disks (taken from the heap)\n");
            any = 1;
        }
        scopy(name, "  ");
        sappend(name, dfs_devname(d));
        os->comma_num(os->free_units(d), num);
        scopy(extra, num);
        sappend(extra, " ");
        sappend(extra, dfs_unit(d));
        sappend(extra, "s free");
        line(name, os->ramdisk_words(d), extra);
    }
    os->putc('\n');
}
