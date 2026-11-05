////////////////////////////////////////////////////////////////////////////////////////
//
// V32BIOS.c - a Vircon32 BIOS that presents itself like a PC BIOS
//
// POST with a memory test, DEL / CTRL+S for SETUP, F8 / CTRL+B for the boot menu.
// Build with Make.sh (or Make.bat); see README.md.
//
////////////////////////////////////////////////////////////////////////////////////////

#title   "V32BIOS"
#version 1.02-dev
#texture BiosTexture "assets/BiosTexture.png"
#sound   BiosSound   "assets/BiosSound.wav"

#include "audio.h"
#include "input.h"
#include "video.h"
#include "time.h"
#include "string.h"
#include "misc.h"
#include "memcard.h"

#include "inc/config.h"
#include "inc/defines.h"
#include "inc/sounds.h"
#include "inc/text.h"
#include "inc/settings.h"
#include "inc/hardware.h"
#include "inc/sound.h"
#include "inc/input.h"
#include "inc/ui.h"
#include "inc/memtest.h"
#include "inc/hostdev.h"
#include "inc/bios.h"

#include "src/regions.c"
#include "src/settings.c"
#include "src/hardware.c"
#include "src/sound.c"
#include "src/input.c"
#include "src/ui.c"
#include "src/memtest.c"
#include "src/hostdev.c"
#include "src/romvol.c"
#include "src/bios.c"
#include "src/post.c"
#include "src/setup.c"
#include "src/boot.c"
#include "src/error.c"

void main (void)
{
    Bios  bios;
    int   action   = POST_BOOT;
    int   device   = DEV_NONE;

    init_regions ();
    bios_init (&bios);

    action         = bios_post (&bios);

    while (TRUE)
    {
        if (action == POST_SETUP)
        {
            bios_setup (&bios);
            // the settings may have changed: start again, without the long tests
            bios.warm  = TRUE;
            action     = bios_post (&bios);
        }
        else
        {
            device     = DEV_NONE;
            if (action == POST_BOOTMENU)
            {
                device = bios_boot_menu (&bios);
            }
            if (device >= 0)
            {
                if (bios_boot (&bios, device))
                {
                    action = POST_SETUP;
                }
                else
                {
                    action = POST_BOOTMENU;
                }
            }
            else
            {
                action = POST_SETUP;
            }
        }
    }
}
