////////////////////////////////////////////////////////////////////////////////////////
//
// V32BIOS.cpp - a Vircon32 BIOS that presents itself like a PC BIOS
//
// POST with a memory test, DEL / CTRL+S for SETUP, F8 / CTRL+B for the boot menu.
// Build with Make.sh (or Make.bat); see README.md.
//
////////////////////////////////////////////////////////////////////////////////////////

#title   "V32BIOS"
#version 1.00
#texture BiosTexture "assets/BiosTexture.png"
#sound   BiosSound   "assets/BiosSound.wav"

#include "audio.h"
#include "input.h"
#include "video.h"
#include "time.h"
#include "string.h"
#include "misc.h"
#include "memcard.h"

#include "inc/config.hpp"
#include "inc/defines.hpp"
#include "inc/sounds.hpp"
#include "inc/text.hpp"
#include "inc/settings.hpp"
#include "inc/hardware.hpp"
#include "inc/sound.hpp"
#include "inc/input.hpp"
#include "inc/ui.hpp"
#include "inc/memtest.hpp"
#include "inc/bios.hpp"

#include "src/regions.cpp"
#include "src/settings.cpp"
#include "src/hardware.cpp"
#include "src/sound.cpp"
#include "src/input.cpp"
#include "src/ui.cpp"
#include "src/memtest.cpp"
#include "src/romvol.cpp"
#include "src/bios.cpp"
#include "src/post.cpp"
#include "src/setup.cpp"
#include "src/boot.cpp"
#include "src/error.cpp"

void main (void)
{
    Bios  bios;
    int   action   = POST_BOOT;
    int   device   = DEV_NONE;

    init_regions ();
    bios.init ();

    action         = bios.post ();

    while (TRUE)
    {
        if (action == POST_SETUP)
        {
            bios.setup ();
            // the settings may have changed: start again, without the long tests
            bios.warm  = TRUE;
            action     = bios.post ();
        }
        else
        {
            device     = DEV_NONE;
            if (action == POST_BOOTMENU)
            {
                device = bios.boot_menu ();
            }
            if (device >= 0)
            {
                if (bios.boot (device))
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
