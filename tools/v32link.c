/* ****************************************************************************
 *  v32link.c -- put a V32DOS kernel into a V32BIOS program image. A host tool.
 *
 *    v32link BIOS.vbin KERNEL.vbin WINDOW OUT.vbin
 *
 *  BIOS.vbin is the assembled BIOS (assemble -b). KERNEL.vbin is the kernel
 *  assembled for the BIOS's address range (assemble -b) behind WINDOW words of
 *  padding, so that every code address in it is already right: it begins at
 *  word WINDOW of the BIOS ROM, 0x10000000 + WINDOW. OUT.vbin is the kernel
 *  image with the BIOS's code in the window: one program, the BIOS first and
 *  the kernel after it. No relocation is needed or done.
 *
 *  The BIOS has to fit in the window, and everything in 1 megaword (the BIOS
 *  ROM's size limit). The BIOS's ROM volume has a header word that says where
 *  the kernel starts, zero as built (V32BIOS romvol.cpp: "V32R", 1, words,
 *  KERNEL); this sets it to 0x10000000 + WINDOW. A BIOS without that header is
 *  refused: it could not tell that it has a kernel.
 *
 *  VBIN: "V32-VBIN" (8 bytes), the number of words (4 bytes), the words (little
 *  endian).
 *
 *  Build:   cc -O2 -o v32link v32link.c
 * ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int u32;

#define BIOS_BASE   0x10000000u
#define BIOS_WORDS  0x100000u       /* MaximumBiosProgramROM */
#define VOL_MAGIC   0x52323356u

static u32 *load(const char *path, u32 *n)
{
    FILE *f = fopen(path, "rb");
    unsigned char h[12], *b;
    u32 *w;
    u32 i;

    if (!f) {
        perror(path);
        exit(1);
    }
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "V32-VBIN", 8) != 0) {
        fprintf(stderr, "v32link: %s is not a VBIN file\n", path);
        exit(1);
    }
    *n = h[8] | h[9] << 8 | h[10] << 16 | (u32)h[11] << 24;
    b = malloc(4 * (size_t)*n + 4);
    w = malloc(4 * (size_t)*n + 4);
    if (fread(b, 4, *n, f) != *n) {
        fprintf(stderr, "v32link: %s is shorter than its header says\n", path);
        exit(1);
    }
    for (i = 0; i < *n; i++)
        w[i] = b[4 * i] | b[4 * i + 1] << 8 | b[4 * i + 2] << 16 | (u32)b[4 * i + 3] << 24;
    free(b);
    fclose(f);
    return w;
}

int main(int argc, char **argv)
{
    u32 nb, nk, window, i, found = 0, at = 0;
    u32 *bios, *kern;
    FILE *f;

    if (argc != 5) {
        fprintf(stderr, "usage: v32link BIOS.vbin KERNEL.vbin WINDOW OUT.vbin\n");
        return 2;
    }
    window = (u32)strtoul(argv[3], NULL, 0);
    bios = load(argv[1], &nb);
    kern = load(argv[2], &nk);
    if (nb > window) {
        fprintf(stderr, "v32link: the BIOS is %u words, more than the %u-word window\n", nb, window);
        return 1;
    }
    if (nk <= window || nk > BIOS_WORDS) {
        fprintf(stderr, "v32link: the kernel image is %u words (window %u, the BIOS ROM holds %u)\n",
                nk, window, BIOS_WORDS);
        return 1;
    }
    for (i = 0; i + 3 < nb; i++)
        if (bios[i] == VOL_MAGIC && bios[i + 1] == 1 && bios[i + 3] == 0) {
            at = i;
            found++;
        }
    if (found != 1) {
        fprintf(stderr, "v32link: %u ROM volume headers in the BIOS (need exactly one)\n", found);
        return 1;
    }
    bios[at + 3] = BIOS_BASE + window;
    memcpy(kern, bios, 4 * (size_t)nb);
    f = fopen(argv[4], "wb");
    if (!f) {
        perror(argv[4]);
        return 1;
    }
    fwrite("V32-VBIN", 1, 8, f);
    for (i = 0; i < 4; i++)
        fputc((nk >> (8 * i)) & 255, f);
    for (i = 0; i < nk; i++) {
        int k;
        for (k = 0; k < 4; k++)
            fputc((kern[i] >> (8 * k)) & 255, f);
    }
    fclose(f);
    printf("v32link: BIOS %u words in a window of %u, kernel at 0x%08X, %u words in all (%u%% of the BIOS ROM)\n",
           nb, window, BIOS_BASE + window, nk, (unsigned)((unsigned long long)nk * 100 / BIOS_WORDS));
    return 0;
}
