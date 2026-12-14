/* MOVE.C -- a box the gamepad moves: the shape of every game in chapters 24 to 26.
 *   CC MOVE.C        then  MOVE
 * D-pad (or the arrows / WASD) moves, A (Space) beeps, Y (Esc) goes back to DOS. */
#include "dosmod.h"
#include <stdio.h>

#define SIZE  32
#define SPEED 4

static int bx = 304, by = 164;          /* the box's top left corner */
static int beeps = 0;

static void update(void)
{
    int p = os->pad(0);

    if (p < 0)                          /* no gamepad (or keyboard) on port 0 */
        return;
    if (p & (1 << DOS_PAD_LEFT))  bx -= SPEED;
    if (p & (1 << DOS_PAD_RIGHT)) bx += SPEED;
    if (p & (1 << DOS_PAD_UP))    by -= SPEED;
    if (p & (1 << DOS_PAD_DOWN))  by += SPEED;
    if (bx < 0) bx = 0;
    if (bx > DOS_SCREEN_W - SIZE) bx = DOS_SCREEN_W - SIZE;
    if (by < 40) by = 40;
    if (by > DOS_SCREEN_H - SIZE) by = DOS_SCREEN_H - SIZE;
    if (os->pad_frames(0, DOS_PAD_A) == 1) {   /* just pressed: once per press */
        os->sound(0, 880, 6);
        beeps++;
    }
}

static void draw(void)
{
    char line[40];

    os->gfx_clear(1);                           /* blue: colours 0..15 are the text screen's */
    os->gfx_rect(0, 0, DOS_SCREEN_W, 32, 0);
    sprintf(line, "BEEPS %d", beeps);
    os->gfx_text(8, 6, line, 15, 1);
    os->gfx_text(400, 6, "Y: BACK TO DOS", 7, 1);
    os->gfx_rect(bx, by, SIZE, SIZE, DOS_RGB(255, 200, 0));
}

void main(void)
{
    os->gfx_begin();
    for (;;) {
        update();
        if (os->pad_frames(0, DOS_PAD_Y) == 1 || os->breakhit())
            break;
        draw();
        os->frame();                            /* show it, wait for the next frame */
    }
    os->gfx_end();
    printf("The box stopped at %d,%d after %d beeps.\n", bx, by, beeps);
}
