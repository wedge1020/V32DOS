/* ****************************************************************************
 *  format.c -- FORMAT: prepare a device, as a loadable PROGRAM
 *  (C:\DOS\FORMAT.COM). Needs API version 10.
 *
 *    FORMAT MEM: [/B | /W] [/S[n]]      a volume of the memory card
 *    FORMAT RAM: [/B | /W]              a RAM disk
 *
 *  /B makes a byte-addressed volume (BYTEADDR.SYS must be on for it), /W a
 *  word-addressed one; with neither the volume keeps the addressing it has (a
 *  blank one is word-addressed). /S makes a compressed volume, n:1 (2 to 6,
 *  default 3; SPACESAVE.SYS must be on, and the boot volume cannot be
 *  compressed); /S0 a plain one. The exit status (IF ERRORLEVEL) is 0 when the
 *  device was prepared, 1 when it was not.
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"

/* Take /B, /W and /S[n] out of the command line: tail loses the switches.
 * Returns 1 for /B (byte-addressed), 0 for /W (word-addressed), -1 for
 * neither, -2 for a switch it does not know; *space is n for /Sn (3 for /S
 * alone: compressed to n:1, 2 to 6), 0 for /S0 (not compressed), -1 when
 * there is no /S. */
static int format_switch(char *tail, int *space)
{
    char rest[DOS_LINE_MAX];
    int i = 0, j = 0, mode = -1;

    *space = -1;
    while (tail[i] != '\0') {
        if (tail[i] == '/' && upch(tail[i + 1]) == 'S') {
            i += 2;
            if (tail[i] >= '0' && tail[i] <= '9') {
                *space = tail[i] - '0';
                i++;
            } else {
                *space = 3;
            }
            if (*space == 1 || *space > 6 || (tail[i] != '\0' && tail[i] != ' ' && tail[i] != '\t'))
                return -2;
            continue;
        }
        if (tail[i] == '/') {
            if ((upch(tail[i + 1]) == 'B' || upch(tail[i + 1]) == 'W') &&
                (tail[i + 2] == '\0' || tail[i + 2] == ' ' || tail[i + 2] == '\t'))
                mode = upch(tail[i + 1]) == 'B';
            else
                return -2;
            i += 2;
            continue;
        }
        rest[j] = tail[i];
        j++;
        i++;
    }
    rest[j] = '\0';
    scopy(tail, rest);
    return mode;
}

/* "MEM:", "M:", "RAM" -> the device; 0: not a device name. An empty tail
 * means the current device. */
static int parse_device_arg(char *tail, int *device)
{
    char dev[12];
    int i = 0, j = 0;

    while (tail[i] == ' ' || tail[i] == '\t')
        i++;
    if (tail[i] == '\0') {
        *device = os->drive();
        return 1;
    }
    while (((tail[i] >= 'A' && tail[i] <= 'Z') ||
            (tail[i] >= 'a' && tail[i] <= 'z') ||
            (j > 0 && tail[i] >= '0' && tail[i] <= '9')) && j < 11) {
        dev[j] = upch(tail[i]);
        j++;
        i++;
    }
    if (tail[i] != ':' && tail[i] != '\0')
        return 0;
    dev[j] = '\0';
    *device = dos_dev_by_name(dev);
    if (*device < 0)
        return 0;
    return 1;
}

static int is_card(int device)
{
    return DOS_DEV_IS_CARD(device) || DOS_DEV_IS_DISK(device);      /* a volume SPACESAVE.SYS can compress */
}

static int fail(void)
{
    os->set_errorlevel(1);
    return 0;
}

void main(void)
{
    char tail[DOS_LINE_MAX];
    int device, c, mode, space, said = 0;

    scopy(tail, os->args);
    mode = format_switch(tail, &space);
    if (mode == -2 || !parse_device_arg(tail, &device)) {
        printf("Usage: FORMAT device [/B | /W] [/S[n]]\n\n");
        printf("  device  MEM: .. MEM8:   a volume of the memory card\n");
        printf("          DISK: .. DISK8: a volume of a host disk\n");
        printf("          RAM: .. RAM7:   a RAM disk\n");
        printf("  /B      byte-addressed (needs BYTEADDR.SYS)\n");
        printf("  /W      word-addressed (the default)\n");
        printf("  /S[n]   compressed, n:1 with n from 2 to 6, default 3 (needs SPACESAVE.SYS);\n");
        printf("          /S0 makes a plain volume; not for RAM disks\n");
        fail();
        return;
    }
    if (dfs_state[device] == DOS_ST_ABSENT) {
        printf("%s is not mounted\n", dfs_devname(device));
        fail();
        return;
    }
    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS) {
        printf("%s is read-only\n", dfs_devname(device));
        fail();
        return;
    }
    if (dfs_state[device] == DOS_ST_NOCARD) {
        printf("No memory card in %s\n", dfs_devname(device));
        fail();
        return;
    }
    if (space > 0) {
        if (!is_card(device)) {
            printf("Only a memory card or host disk volume can be compressed\n");
            fail();
            return;
        }
        if (device == os->boot_device()) {
            printf("%s is the boot device and cannot be compressed\n", dfs_devname(device));
            fail();
            return;
        }
        if (!os->driver_serving(device, 1)) {
            printf("SPACESAVE.SYS is not loaded for %s\n", dfs_devname(device));
            fail();
            return;
        }
    }
    if (mode == 1 && !os->driver_serving(device, 0)) {
        printf("BYTEADDR.SYS is not loaded for %s (see C:\\BYTEADDR.TXT)\n", dfs_devname(device));
        fail();
        return;
    }
    printf("\nAll data on %s will be lost!\n", dfs_devname(device));
    printf("Proceed with format (Y/N)? ");
    os->flush();
    do {
        c = os->getkey();
    } while ((c >= 1 && c <= 4) || (c >= 14 && c <= 25));       /* not the arrows and F keys */
    if (c == 'y' || c == 'Y') {
        if (space > 0 && DOS_DEV_IS_DISK(device)) {
            printf("Y\n\nFormatting a compressed host disk volume (this can take a while) ");
            os->flush();
            said = 1;
        }
        if (!os->format(device, mode, space)) {
            printf(said ? "\n\n" : "Y\n\n");
            os->print_error();
            return;
        }
        printf(said ? "\n\nFormat complete (%s-addressed%s).\n" : "Y\n\nFormat complete (%s-addressed%s).\n", dfs_unit(device),
               os->driver_serving(device, 2) ? ", compressed" : "");
    } else {
        printf("N\nFormat cancelled.\n");
        fail();
    }
}
