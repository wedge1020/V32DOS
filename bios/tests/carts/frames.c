// test cart: draws a bouncing counter once a frame (per-frame work + WAIT)
#include "video.h"
#include "time.h"
#include "string.h"

int counter;
int frames;
int tick;

void main (void)
{
    int [16] text;
    counter = 0; frames = 0;
    while (1)
    {
        clear_screen (color_blue);
        counter = counter + 1;
        itoa (counter, text, 10);
        print_at (300, 160, text);
        frames  = get_frame_counter ();
        end_frame ();
    }
}
