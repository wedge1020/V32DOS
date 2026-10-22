/* ****************************************************************************
 *  ramdisk.c -- RAMDISK: make and remove RAM disks, as a loadable PROGRAM
 *  (C:\DOS\RAMDISK.COM). There are up to eight: RAM: (made at boot) and
 *  RAM1: ... RAM7:. See docs/COMMAND.md.
 *
 *    RAMDISK                  list the RAM disks and their sizes
 *    RAMDISK size             make a new one in the first free name
 *    RAMDISK size name        make (or make again, empty) the named one
 *    RAMDISK /D name          take the named one away
 *
 *  A size is digits and then K (x 1024) or M (x 1048576), else words:
 *  from 16K to 1M. The disk is made formatted and empty.
 * ****************************************************************************/

#include "dosmod.h"

static int rd_size(char *s)
{
    int n = 0, i = 0;

    if (s[0] < '0' || s[0] > '9')
        return -1;
    while (s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        if (n > 4194304)
            return -1;
        i++;
    }
    if (s[i] == 'K' || s[i] == 'k') {
        n *= 1024;
        i++;
    } else if (s[i] == 'M' || s[i] == 'm') {
        n *= 1048576;
        i++;
    }
    if (s[i] != '\0')
        return -1;
    return n;
}

/* the next word of the arguments into w; returns the position after it */
static int rd_word(char *a, int i, char *w)
{
    int j = 0;

    while (a[i] == ' ' || a[i] == '\t')
        i++;
    while (a[i] != '\0' && a[i] != ' ' && a[i] != '\t' && j < 30) {
        w[j] = upch(a[i]);
        j++;
        i++;
    }
    w[j] = '\0';
    return i;
}

static int rd_device(char *name)
{
    int n = slen(name);
    int d;

    if (n > 0 && name[n - 1] == ':')
        name[n - 1] = '\0';
    d = dos_dev_by_name(name);
    if (d < 0 || !os->is_ram(d)) {
        os->puts("Not a RAM disk: ");
        os->puts(name);
        os->putc('\n');
        return -1;
    }
    return d;
}

static void rd_list(void)
{
    char num[24];
    int d, n = 0;

    for (d = 0; d < DOS_DEVICES; d++) {
        if (!os->is_ram(d) || os->ramdisk_words(d) == 0)
            continue;
        os->comma_num(os->ramdisk_words(d), num);
        os->puts("  ");
        os->puts(dfs_devname(d));
        os->puts(" ");
        os->puts(num);
        os->puts(" words\n");
        n++;
    }
    if (n == 0)
        os->puts("No RAM disks.\n");
}

void main(void)
{
    char w1[32], w2[32];
    char *a = os->args;
    int i, size, device, remove = 0;

    i = rd_word(a, 0, w1);
    if (w1[0] == '\0') {
        rd_list();
        return;
    }
    if (w1[0] == '/' && w1[1] == 'D' && w1[2] == '\0') {
        i = rd_word(a, i, w2);
        device = w2[0] == '\0' ? -1 : rd_device(w2);
        if (device < 0) {
            if (w2[0] == '\0')
                os->puts("Usage: RAMDISK /D name\n");
            return;
        }
        if (device == DOS_DEV_RAM) {
            os->puts("RAM: cannot be removed\n");
            return;
        }
        if (!os->ramdisk_remove(device)) {
            os->print_error();
            return;
        }
        os->puts(dfs_devname(device));
        os->puts(" removed\n");
        return;
    }
    size = rd_size(w1);
    if (size < 0) {
        os->puts("Usage: RAMDISK [size [name]] | RAMDISK /D name\n");
        return;
    }
    device = -1;
    rd_word(a, i, w2);
    if (w2[0] != '\0') {
        device = rd_device(w2);
        if (device < 0)
            return;
    }
    device = os->ramdisk_create(device, size);
    if (device < 0) {
        os->print_error();
        return;
    }
    os->puts(dfs_devname(device));
    os->puts(" made\n");
}
