/* ****************************************************************************
 *  bootsim.c -- a reference for the BIOS side of the V32DOS boot sector:
 *  reads the memory card's boot sector, relocates the boot image it finds
 *  there, runs it, and prints what it left in RAM.
 *
 *  The V32BIOS would do exactly this (docs/BOOT.md), before it zeroes the
 *  rest of RAM and jumps to the image. Here it is a cartridge, so that the
 *  algorithm can be tried on a real card image in the emulator:
 *
 *    make bootsim                      (bin/bootsim.v32)
 *    then play it with a card in the slot, e.g. V32SHOT_CARD=card.memc
 *
 *  A BIOS has no malloc: addresses are fixed. LOAD is where the image goes
 *  (above the BIOS's own storage, below the stack), SCRATCH holds the
 *  payload while it is checked.
 * ****************************************************************************/
#include <stdio.h>
#include <v32term.h>
#include <video.h>
#include <input.h>
#include <memcard.h>

#define LOAD      0x100000          /* the relocated image */
#define SCRATCH   0x180000          /* the payload as read from the card */
#define MAILBOX   0x200000          /* what mod/bootdemo.c writes */

#define CODE_BASE 0x20000000        /* where v32mod built the image to run */

/* show the screen and wait (a halted cartridge cannot be photographed) */
static void stop(void)
{
    v32term_flush();
    for (;;)
        end_frame();
}

void main(void)
{
    int hdr[4], bs[136];
    int *pay = (int *)SCRATCH;
    int *code = (int *)LOAD;
    int *mail = (int *)MAILBOX;
    int i, sum, nimage, ndata, ncode, ndatar, *rel, data, w;
    void (*fn)(void);

    v32term_init();
    v32_stdio_terminal();
    printf("bootsim: the BIOS side of the V32DOS boot sector\n\n");
    if (!card_is_connected()) {
        printf("no card\n");
        stop();
    }
    /* the card header: ours, version 4 (partitioned), boot sector pointer */
    card_read_data((char *)hdr, 20, 4);
    printf("card header: magic %08x version %d boot sector at %d, %d words\n",
           hdr[0], hdr[1], hdr[2], hdr[3]);
    if (hdr[0] != 0x56334446 || hdr[1] != 4 || hdr[2] != 88 || hdr[3] < 136 ||
        hdr[3] > 4096) {
        printf("BOOT_NO_SECTOR (no boot pointer)\n");
        stop();
    }
    card_read_data((char *)bs, hdr[2], 136);
    if (bs[0] != 0x42323356 || bs[3] <= 4 || bs[3] > hdr[3] - 136) {
        printf("BOOT_NO_SECTOR (bad boot sector)\n");
        stop();
    }
    printf("boot sector v%d: payload %d words, entry offset %d\n",
           bs[1], bs[3], bs[4]);
    if (bs[1] != 2) {
        printf("(fixed-address images are not handled here)\n");
        stop();
    }
    card_read_data((char *)pay, hdr[2] + 136, bs[3]);
    sum = 0;
    for (i = 0; i < bs[3]; i++)
        sum += pay[i];
    if (sum != bs[5]) {
        printf("BOOT_NO_SECTOR (checksum)\n");
        stop();
    }
    /* the payload: nimage, ndata, ncode, ndatar, the image, the two lists */
    nimage = pay[0];
    ndata = pay[1];
    ncode = pay[2];
    ndatar = pay[3];
    if (nimage < 5 || 4 + nimage + ncode + ndatar != bs[3]) {
        printf("BOOT_NO_SECTOR (sizes)\n");
        stop();
    }
    data = LOAD + nimage;                 /* the globals follow the image */
    for (i = 0; i < nimage; i++)
        code[i] = pay[4 + i];
    for (i = 0; i < ndata; i++)
        code[nimage + i] = 0;             /* (RAM is already zero in a BIOS) */
    rel = pay + 4 + nimage;
    for (i = 0; i < ncode; i++) {         /* code addresses move */
        w = rel[i];
        code[w] += LOAD - CODE_BASE;
    }
    rel += ncode;
    for (i = 0; i < ndatar; i++) {        /* data addresses: the globals' base */
        w = rel[i];
        code[w] += data;
    }
    printf("image loaded at %x, globals at %x\n\n", LOAD, data);
    for (i = 0; i < 6; i++)
        mail[i] = 0;
    /* the image begins "call init / call main / hlt": the BIOS jumps to
     * LOAD + entry offset; here we call the two, to get control back */
    fn = (void (*)(void))code[1];
    fn();
    fn = (void (*)(void))code[3];
    fn();
    printf("mailbox: %x %d %d %d %d\n", mail[0], mail[1], mail[2], mail[3],
           mail[4]);
    if (mail[0] == 0xB007 && mail[1] == 42 && mail[2] == 'r' &&
        mail[3] == 30 && mail[4] == 25)
        printf("boot image relocated correctly\n");
    else
        printf("RELOCATION FAILED\n");
    stop();
}
