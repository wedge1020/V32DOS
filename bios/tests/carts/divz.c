#include "video.h"
#include "time.h"
int zero;
void main (void)
{
    int a;
    zero = 0;
    clear_screen (color_blue);
    a = 100 / zero;
    end_frame ();
}
