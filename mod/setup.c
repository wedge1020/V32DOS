/* ****************************************************************************
 *  setup.c -- SETUP: install V32DOS on the memory card, as a loadable PROGRAM
 *  (C:\DOS\SETUP.COM). Needs API version 8 (partition, format, device_line).
 *
 *    SETUP        run the installer
 *    SETUP /P     first ask "Run SETUP now?" (the AUTOEXEC.BAT of the install
 *                 disks, so that every boot without a prepared card offers it)
 *
 *  It asks how many volumes the card gets (1 to 4), the size of each, whether
 *  each is word- or byte-addressed and whether it is compressed (SPACESAVE;
 *  not the first volume, which is the one that boots), partitions and formats
 *  the card, writes CONFIG.SYS and AUTOEXEC.BAT on MEM: with the DEVICE= lines
 *  the choices need, and copies the commands to MEM:\DOS.
 * ****************************************************************************/

#include "dosmod.h"

#define COPY_MAX 64

static int src;                        /* the install source: B: (the BIOS ROM disk) or C: */

static int vol_dev(int i)
{
    return i == 0 ? DOS_DEV_MEM : DOS_DEV_MEM2 + i - 1;
}

static int ask_yn(char *question)
{
    int c;

    os->puts(question);
    os->puts(" (Y/N)? ");
    os->flush();
    for (;;) {
        c = os->getkey();
        if (c == 'y' || c == 'Y' || c == 'n' || c == 'N' || c == 27)
            break;
    }
    if (c == 'y' || c == 'Y') {
        os->puts("Y\n");
        return 1;
    }
    os->puts("N\n");
    return 0;
}

/* "64K", "2M", "20000": words; 0 for an empty line; -1 for rubbish */
static int parse_size(char *s)
{
    int n = 0, i = 0, any = 0;

    while (s[i] == ' ')
        i++;
    while (s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        any = 1;
        i++;
    }
    if (!any)
        return s[i] == '\0' ? 0 : -1;
    if (s[i] == 'k' || s[i] == 'K') {
        n = n * 1024;
        i++;
    } else if (s[i] == 'm' || s[i] == 'M') {
        n = n * 1048576;
        i++;
    }
    while (s[i] == ' ')
        i++;
    return s[i] == '\0' ? n : -1;
}

static void put_str(int h, char *s)
{
    int i = 0;

    while (s[i] != '\0') {
        os->fputc(h, s[i]);
        i++;
    }
}

static int write_text(char *name, char *text)
{
    int h = os->fopen(name, 1);

    if (h < 0) {
        os->print_error();
        return 0;
    }
    put_str(h, text);
    os->fclose(h);
    return 1;
}

/* is this entry of the install disk a command to copy: \DOS\NAME.COM,
 * leaving out the two big ones (ZM and ASM) and SETUP itself */
static int wanted(char *path, int big)
{
    int n = slen(path);
    char name[DOS_MAX_PATH];

    if (n < 9 || path[0] != '\\' || upch(path[1]) != 'D' || upch(path[2]) != 'O' ||
        upch(path[3]) != 'S' || path[4] != '\\')
        return 0;
    if (!streq(path + n - 4, ".COM"))
        return 0;
    os->path_last(path, name);
    if (streq(name, "SETUP.COM"))
        return 0;
    if (!big && (streq(name, "ZM.COM") || streq(name, "ASM.COM")))
        return 0;
    return 1;
}

static int copy_one(char *from, char *to)
{
    int h1, h2, c;

    h1 = os->fopen(from, 0);
    if (h1 < 0)
        return 0;
    h2 = os->fopen(to, 1);
    if (h2 < 0) {
        os->fclose(h1);
        return 0;
    }
    for (;;) {
        c = os->fgetc(h1);
        if (c < 0)
            break;
        os->fputc(h2, c);
    }
    os->fclose(h1);
    os->fclose(h2);
    return 1;
}

static void copy_root(char *name)
{
    char from[DOS_MAX_PATH + 16];
    char to[DOS_MAX_PATH + 16];

    scopy(from, dfs_devname(src));
    sappend(from, "\\");
    sappend(from, name);
    scopy(to, "MEM:\\");
    sappend(to, name);
    if (os->exists(from))
        copy_one(from, to);
}

static void install_commands(int mode1)
{
    char num[24];
    char from[DOS_MAX_PATH + 16];
    char to[DOS_MAX_PATH + 16];
    char name[DOS_MAX_PATH];
    int i, need, big, count, fail = 0, free;

    for (big = 1; big >= 0; big--) {
        need = 0;
        count = 0;
        for (i = 0; i < DFS_ENTRIES; i++)
            if (dfs_dir[src][i].path[0] != '\0' &&
                wanted(dfs_dir[src][i].path, big)) {
                need += dfs_dir[src][i].size;
                count++;
            }
        if (mode1)
            need = need / 4 + count;
        free = os->free_units(DOS_DEV_MEM);
        if (need + 64 < free)
            break;
        if (big == 0) {
            os->puts("There is no room on MEM: for the commands; use a larger first volume.\n");
            return;
        }
    }
    os->comma_num(need, num);
    os->puts(big ? "The commands (" : "The commands, without ZM and ASM (");
    os->puts(num);
    os->puts(" ");
    os->puts(dfs_unit(DOS_DEV_MEM));
    os->puts("s)");
    if (!ask_yn(" are copied to MEM:\\DOS. Do it"))
        return;
    os->mkdir("MEM:\\DOS");
    for (i = 0; i < DFS_ENTRIES && !fail; i++) {
        if (dfs_dir[src][i].path[0] == '\0' ||
            !wanted(dfs_dir[src][i].path, big))
            continue;
        os->path_last(dfs_dir[src][i].path, name);
        scopy(from, dfs_devname(src));
        sappend(from, dfs_dir[src][i].path);
        scopy(to, "MEM:\\DOS\\");
        sappend(to, name);
        os->puts("  ");
        os->puts(name);
        os->putc('\n');
        if (!copy_one(from, to)) {
            os->puts("  failed: ");
            os->print_error();
            fail = 1;
        }
    }
    /* the interpreter and the drivers, in the root (a byte-addressed boot volume reads the
     * driver from where it is installed) */
    if (!fail) {
        copy_root("COMMAND.COM");
        copy_root("BYTEADDR.SYS");
        copy_root("SPACESAVE.SYS");
    }
}

void main(void)
{
    char line[40];
    char num[24];
    char cfg[400];
    int size[DOS_VOLUMES];
    int mode[DOS_VOLUMES];
    int space[DOS_VOLUMES];
    int count, i, n, c, anybyte = 0, anyspace = 0, total;
    int ok;
    char *t = os->args;

    for (i = 0; t[i] == ' '; i++)
        ;
    if (t[i] == '/' && (t[i + 1] == 'p' || t[i + 1] == 'P')) {
        if (!os->card_present()) {
            os->puts("\nNo memory card is inserted. Insert one and run SETUP to install V32DOS.\n");
            return;
        }
        os->puts("\nWelcome to V32DOS.\n");
        if (!ask_yn("Run SETUP now to install V32DOS on the memory card"))
            return;
    }
    os->puts("\nV32DOS SETUP\n");
    os->puts("============\n");
    if (!os->card_present()) {
        os->puts("There is no memory card in the slot.\n");
        return;
    }
    /* the install source: the BIOS ROM disk when there is one (the whole set), else the cart */
    src = (dfs_state[DOS_DEV_BIOS] == DOS_ST_READY && os->exists("B:\\DOS\\DIR.COM")) ?
          DOS_DEV_BIOS : DOS_DEV_CART;
    os->puts("Install source: ");
    os->puts(dfs_devname(src));
    os->putc('\n');
    os->puts("SETUP divides the memory card into volumes, formats them, and puts\n");
    os->puts("V32DOS on the first one (MEM:), which is the volume that boots.\n");
    os->puts("Number of volumes (1-4, ESC to cancel)? ");
    os->flush();
    for (;;) {
        c = os->getkey();
        if ((c >= '1' && c <= '4') || c == 27)
            break;
    }
    if (c == 27) {
        os->puts("\nCancelled.\n");
        return;
    }
    count = c - '0';
    os->putd(count);
    os->putc('\n');

    os->comma_num(CARD_USABLE - PART_FIRST, num);
    os->puts("The volumes share ");
    os->puts(num);
    os->puts(" words. Sizes are in words, or K (1024 words) or M; at\n");
    os->puts("least 16K. ENTER takes an equal share of what is left.\n");
    os->puts("Word addressing stores a character per word and needs no driver; byte\n");
    os->puts("addressing (BYTEADDR.SYS) stores four, so a volume holds four times as much.\n");
    os->puts("Compression (SPACESAVE.SYS) makes a volume hold 2 to 6 times more, but\n");
    os->puts("the first volume cannot be compressed: it has to be read at boot.\n");
    for (i = 0; i < DOS_VOLUMES; i++) {
        size[i] = 0;
        mode[i] = 0;
        space[i] = 0;
    }
    for (i = 0; i < count; i++) {
        os->putc('\n');
        os->puts(dfs_devname(vol_dev(i)));
        os->puts(" size? ");
        os->flush();
        os->getline(line, 40);
        n = parse_size(line);
        if (n < 0 || (n > 0 && n < PART_MIN)) {
            os->puts("That is not a size. Cancelled.\n");
            return;
        }
        size[i] = n;
        os->puts("  Addressing: W = word, B = byte (ENTER = word)? ");
        os->flush();
        for (;;) {
            c = os->getkey();
            if (c == 'w' || c == 'W' || c == 'b' || c == 'B' || c == 13 || c == 10)
                break;
        }
        mode[i] = (c == 'b' || c == 'B') ? 1 : 0;
        os->puts(mode[i] ? "Byte\n" : "Word\n");
        if (mode[i])
            anybyte = 1;
        if (i > 0) {
            os->puts("  Compression: 2-6 = n:1, ENTER = none? ");
            os->flush();
            for (;;) {
                c = os->getkey();
                if ((c >= '2' && c <= '6') || c == 13 || c == 10 || c == 'n' || c == 'N')
                    break;
            }
            if (c >= '2' && c <= '6') {
                space[i] = c - '0';
                os->putd(space[i]);
                os->puts(":1\n");
                anyspace = 1;
            } else {
                os->puts("None\n");
            }
        }
    }

    os->puts("\nPlan:\n");
    for (i = 0; i < count; i++) {
        os->puts("  ");
        os->puts(dfs_devname(vol_dev(i)));
        os->puts("  ");
        if (size[i] == 0) {
            os->puts("equal share");
        } else {
            os->comma_num(size[i], num);
            os->puts(num);
            os->puts(" words");
        }
        os->puts(mode[i] ? ", byte-addressed" : ", word-addressed");
        if (space[i]) {
            os->puts(", compressed ");
            os->putd(space[i]);
            os->puts(":1");
        }
        os->putc('\n');
    }
    n = 0;
    for (i = 0; i < count; i++)
        n += size[i] > 0 ? size[i] : PART_MIN;
    if (n > CARD_USABLE - PART_FIRST) {
        os->puts("\nThose sizes do not fit on the card. Run SETUP again.\n");
        return;
    }
    os->puts("\nEVERYTHING on the memory card will be erased!\n");
    if (!ask_yn("Install"))  {
        os->puts("Cancelled.\n");
        return;
    }

    if (anybyte && !os->device_line("BYTEADDR.SYS")) {
        os->puts("BYTEADDR.SYS could not be loaded. Cancelled.\n");
        return;
    }
    if (anyspace && !os->device_line("SPACESAVE.SYS")) {
        os->puts("SPACESAVE.SYS could not be loaded. Cancelled.\n");
        return;
    }
    os->puts("Partitioning and formatting...\n");
    os->flush();
    if (!os->partition(count, size, mode)) {
        os->puts("The card could not be prepared (the sizes do not fit?).\n");
        return;
    }
    ok = 1;
    for (i = 1; i < count && ok; i++)
        if (space[i]) {
            os->puts("Compressing ");
            os->puts(dfs_devname(vol_dev(i)));
            os->puts("...\n");
            os->flush();
            if (!os->format(vol_dev(i), mode[i], space[i])) {
                os->puts("Could not compress ");
                os->puts(dfs_devname(vol_dev(i)));
                os->puts(": ");
                os->print_error();
                ok = 0;
            }
        }
    if (!ok)
        return;

    /* CONFIG.SYS: the drivers the choices need */
    scopy(cfg, "REM V32DOS configuration, written by SETUP.\nDEVICE=MEM:\n");
    if (anybyte)
        sappend(cfg, "DEVICE=BYTEADDR.SYS\n");
    if (anyspace)
        sappend(cfg, "DEVICE=SPACESAVE.SYS\n");
    os->puts("Writing CONFIG.SYS and AUTOEXEC.BAT\n");
    if (!write_text("MEM:\\CONFIG.SYS", cfg))
        return;
    if (!write_text("MEM:\\AUTOEXEC.BAT",
                    "ECHO Welcome to V32DOS.\nECHO Type HELP for the commands, MEM or FDISK to look around.\nDATE\nTIME\n"))
        return;
    install_commands(mode[0]);

    os->puts("\nSETUP is complete. V32DOS now boots from MEM:.\n");
    total = os->free_units(DOS_DEV_MEM);
    os->comma_num(total, num);
    os->puts("MEM: has ");
    os->puts(num);
    os->putc(' ');
    os->puts(dfs_unit(DOS_DEV_MEM));
    os->puts("s free. Restart the console to boot from it.\n");
}
