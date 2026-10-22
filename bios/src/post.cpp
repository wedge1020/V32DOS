////////////////////////////////////////////////////////////////////////////////////////
//
// post.cpp - POST: the power-on self test and its screen
//
// The stages (see bios.hpp): the logo and header for a moment; the memory test, with its
// steady tick; the device list, a line at a time; the beep; and the boot
// delay, during which DEL / CTRL+S, F8 / CTRL+B and ESC are looked for, as they are all
// the way through. The screen is drawn from scratch every frame by post_draw().
//
//   DEL, CTRL+S, gamepad START   enter SETUP (after the memory test)
//   F8, CTRL+B, gamepad Y        the boot menu
//   ESC, gamepad X or B          skip the memory test
//
////////////////////////////////////////////////////////////////////////////////////////

// the row each part of the screen is on
#define  ROW_TITLE               0
#define  ROW_CPU                 5
#define  ROW_MEMORY              6
#define  ROW_MEMORY_DETAIL       7
#define  ROW_DEVICES             8
#define  ROW_HINT                15
#define  ROW_STATUS              16
#define  ROW_ID                  17
#define  VALUE_COL               17      // where the values start

static int is_setup_key (int key)
{
    return (key == KEY_DELETE) || (key == KEY_SETUP) || (key == KEY_PAD_START);
}

static int is_menu_key (int key)
{
    return (key == KEY_F8) || (key == KEY_BOOTMENU) || (key == KEY_PAD_Y);
}

static int is_escape_key (int key)
{
    return (key == KEY_ESCAPE) || (key == KEY_PAD_X) || (key == KEY_PAD_B);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// post_memory_line(): "Memory Test    : ..." and, when it failed, the details
//
void Bios::post_memory_line (int row)
{
    int   buffer[64];
    Text  line;
    int   color    = COLOR_POST_BRIGHT;

    ui_text (0, row, "Memory Test", COLOR_POST_TEXT);
    ui_text (VALUE_COL - 2, row, ":", COLOR_POST_TEXT);

    line.init (buffer);

    if (memtest.state == MT_FAILED)
    {
        line.str  ("FAILED at ");
        line.hex32 (memtest.fail_address);
        ui_text   (VALUE_COL, row, line.text (), COLOR_BAD);

        line.init (buffer);
        line.str  ("expected ");
        line.hex32 (memtest.fail_expected);
        line.str  (", found ");
        line.hex32 (memtest.fail_found);
        ui_text   (VALUE_COL, row + 1, line.text (), COLOR_BAD);
        return;
    }

    line.decw (memtest.kw (), 4);
    line.str  ("kW");

    if (memtest.state == MT_RUNNING)
    {
        ui_text (VALUE_COL, row, line.text (), color);
        return;
    }

    // finished (or not run)
    ui_text (VALUE_COL, row, line.text (), color);
    if (p_note     == PN_SKIPPED)
    {
        ui_text (VALUE_COL + 8, row, "(skipped)", COLOR_WARN);
    }
    else if (p_note == PN_DISABLED)
    {
        ui_text (VALUE_COL + 8, row, "(test disabled)", COLOR_WARN);
    }
    else if (p_note == PN_WARM)
    {
        ui_text (VALUE_COL + 8, row, "OK (restart: not repeated)", COLOR_OK);
    }
    else
    {
        ui_text (VALUE_COL + 8, row, "OK", COLOR_OK);
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// post_device_lines(): what is plugged in, one line at a time as p_lines says
//
void Bios::post_device_lines (int row)
{
    int   buffer[80];
    Text  line;
    int   port     = 0;
    int   shown    = 0;
    int   order    = 0;
    int   device   = 0;
    int   first    = TRUE;

    // CART:
    if (p_lines > 0)
    {
        ui_text (0, row, "CART", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row, ":", COLOR_POST_TEXT);
        if (hardware.cart_present)
        {
            line.init (buffer);
            line.str  ("Vircon32 Cartridge, ");
            if (hardware.cart_words >= 1024)
            {
                line.dec (hardware.cart_words / 1024);
                line.str ("kW ROM, ");
            }
            else
            {
                line.dec (hardware.cart_words);
                line.str ("W ROM, ");
            }
            line.dec  (hardware.cart_textures);
            line.str  (" tex, ");
            line.dec  (hardware.cart_sounds);
            line.str  (" snd");
            ui_text   (VALUE_COL, row, line.text (), COLOR_POST_BRIGHT);
        }
        else
        {
            ui_text (VALUE_COL, row, "None", COLOR_WARN);
        }
    }

    // MEM:
    if (p_lines > 1)
    {
        ui_text (0, row + 1, "MEM", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 1, ":", COLOR_POST_TEXT);
        if (hardware.card_present)
        {
            line.init (buffer);
            line.str  ("Memory Card, ");
            line.dec  (MEMCARD_KWORDS);
            line.str  ("kW  ");
            if (hardware.card_blank)
            {
                line.str ("[blank]");
            }
            else if (hardware.card_label[0] != 0)
            {
                line.add ('[');
                line.str (hardware.card_label);
                line.add (']');
            }
            else
            {
                line.str ("[unlabeled]");
            }
            ui_text (VALUE_COL, row + 1, line.text (), COLOR_POST_BRIGHT);
        }
        else
        {
            ui_text (VALUE_COL, row + 1, "None", COLOR_WARN);
        }
    }

    // BIOS: the V32DOS kernel in this BIOS's ROM
    if (p_lines > 2)
    {
        ui_text (0, row + 2, "BIOS", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 2, ":", COLOR_POST_TEXT);
        if (romvol_kernel () != 0)
        {
            ui_text (VALUE_COL, row + 2, "V32DOS kernel in ROM, ROM disk B:", COLOR_POST_BRIGHT);
        }
        else
        {
            ui_text (VALUE_COL, row + 2, "ROM disk B: only (no kernel)", COLOR_GREY);
        }
    }

    // the four gamepad ports; the keyboard's is marked
    if (p_lines > 3)
    {
        ui_text (0, row + 3, "Gamepads", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 3, ":", COLOR_POST_TEXT);
        for (port  = 0;
             port <  4;
             port  = port + 1)
        {
            line.init (buffer);
            line.dec  (port + 1);
            line.add  (':');
            if (hardware.pad_present[port] == FALSE)
            {
                line.str ("--");
                ui_text  (VALUE_COL + (port * 8), row + 3, line.text (), COLOR_GREY);
            }
            else if (settings.get (S_KBD) && (settings.get (S_KBDPORT) == port))
            {
                line.str ("Kbd");
                ui_text  (VALUE_COL + (port * 8), row + 3, line.text (), COLOR_POST_HINT);
            }
            else
            {
                line.str ("Pad");
                ui_text  (VALUE_COL + (port * 8), row + 3, line.text (), COLOR_POST_BRIGHT);
            }
        }
    }

    // the keyboard
    if (p_lines > 4)
    {
        ui_text (0, row + 4, "Keyboard", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 4, ":", COLOR_POST_TEXT);
        if (settings.get (S_KBD) == 0)
        {
            ui_text (VALUE_COL, row + 4, "Disabled in SETUP", COLOR_GREY);
        }
        else
        {
            line.init (buffer);
            line.str  ("v32io, Gamepad ");
            line.dec  (settings.get (S_KBDPORT) + 1);
            line.str  (": ");
            if (hardware.pad_present[settings.get (S_KBDPORT)])
            {
                line.str ("found");
                ui_text  (VALUE_COL, row + 4, line.text (), COLOR_POST_BRIGHT);
            }
            else
            {
                line.str ("not found");
                ui_text  (VALUE_COL, row + 4, line.text (), COLOR_WARN);
            }
        }
    }

    // the boot order
    if (p_lines > 5)
    {
        ui_text (0, row + 5, "Boot Order", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 5, ":", COLOR_POST_TEXT);
        line.init (buffer);
        for (order  = 0;
             order <  3;
             order  = order + 1)
        {
            device  = settings.get (S_BOOT1 + order);
            if (device != DEV_NONE)
            {
                if (first == FALSE)
                {
                    line.str (", ");
                }
                line.str (setting_choice_text (S_BOOT1, device));
                first   = FALSE;
                shown   = shown + 1;
            }
        }
        if (shown == 0)
        {
            line.str ("none (all disabled)");
            ui_text  (VALUE_COL, row + 5, line.text (), COLOR_WARN);
        }
        else
        {
            ui_text  (VALUE_COL, row + 5, line.text (), COLOR_POST_BRIGHT);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// post_draw(): the whole POST screen for the state POST is in
//
void Bios::post_draw (void)
{
    int   buffer[80];
    Text  line;
    int   seconds  = 0;
    int   device   = DEV_NONE;
    int   order    = 0;

    ui_begin ();
    ui_clear (COLOR_POST_BG);

    // the header: the logo, the name, and the Vircon32 logo that this BIOS is for
    ui_logo     (6, 4, 1.0);
    ui_text     (12, ROW_TITLE, BIOS_NAME, COLOR_POST_BRIGHT);
    line.init   (buffer);
    line.str    (BIOS_NAME);
    line.str    (" v");
    line.str    (BIOS_VERSION);
    line.str    (" - Vircon32 Compatible BIOS");
    ui_text     (12, ROW_TITLE, line.text (), COLOR_POST_BRIGHT);
    ui_text     (12, ROW_TITLE + 1, BIOS_COPYRIGHT, COLOR_POST_TEXT);
    line.init   (buffer);
    line.str    ("BIOS date ");
    line.str    (BIOS_DATE);
    ui_text     (12, ROW_TITLE + 2, line.text (), COLOR_GREY);
    ui_wordmark (493, 44, 0.5);

    // the processor
    ui_text (0, ROW_CPU, "Main Processor", COLOR_POST_TEXT);
    ui_text (VALUE_COL - 2, ROW_CPU, ":", COLOR_POST_TEXT);
    line.init (buffer);
    line.str  ("V32 CPU @ ");
    line.dec  (CPU_MHZ);
    line.str  (" MHz, 32-bit");
    ui_text   (VALUE_COL, ROW_CPU, line.text (), COLOR_POST_BRIGHT);

    // the memory test is shown from the moment it starts
    if (p_phase >= POST_PHASE_MEMORY)
    {
        post_memory_line (ROW_MEMORY);
    }

    // the devices
    if (p_phase >= POST_PHASE_DEVICES)
    {
        post_device_lines (ROW_DEVICES);
    }

    // the hint, and the line under it that says what is happening
    ui_text (1, ROW_HINT, "Press DEL or CTRL+S to enter SETUP, F8 or CTRL+B for Boot Menu", COLOR_POST_HINT);

    if (p_wanted)
    {
        if (p_want == POST_SETUP)
        {
            ui_text (1, ROW_STATUS, "Entering SETUP ...", COLOR_POST_BRIGHT);
        }
        else
        {
            ui_text (1, ROW_STATUS, "Entering Boot Menu ...", COLOR_POST_BRIGHT);
        }
        if (p_phase == POST_PHASE_MEMORY)
        {
            ui_text (24, ROW_STATUS, "(after the memory test: ESC skips it)", COLOR_GREY);
        }
    }
    else if (p_phase == POST_PHASE_ERROR)
    {
        ui_text (1, ROW_STATUS, "Press ENTER to continue, DEL to enter SETUP", COLOR_WARN);
    }
    else if (p_phase == POST_PHASE_MEMORY)
    {
        ui_text (1, ROW_STATUS, "Press ESC to skip memory test", COLOR_POST_TEXT);
    }
    else if ((p_phase == POST_PHASE_DONE) && (p_countdown > 0))
    {
        // "Booting from CART: in 3 ..." -- the first device that is enabled
        for (order = 2; order >= 0; order = order - 1)
        {
            if (settings.get (S_BOOT1 + order) != DEV_NONE)
            {
                device = settings.get (S_BOOT1 + order);
            }
        }
        seconds     = (p_countdown + 59) / 60;
        line.init   (buffer);
        line.str    ("Booting from ");
        line.str    (setting_choice_text (S_BOOT1, device));
        line.str    (" in ");
        line.dec    (seconds);
        line.str    (" ...");
        ui_text     (1, ROW_STATUS, line.text (), COLOR_POST_BRIGHT);
    }

    // the BIOS id string, as at the bottom of every award of this kind
    ui_text (0, ROW_ID, BIOS_ID_STRING, COLOR_GREY);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// post(): run POST. Returns what the user asked for: POST_SETUP, POST_BOOTMENU, or
// POST_BOOT for neither.
//
int Bios::post (void)
{
    int    key         = 0;
    int    escape      = FALSE;
    int    enter       = FALSE;
    int    timer       = 0;
    int    line_timer  = 0;
    int    quick       = FALSE;
    int    test_mode   = settings.get (S_MEMTEST);

    p_phase        = POST_PHASE_LOGO;
    p_lines        = 0;
    p_errors       = 0;
    p_want         = POST_BOOT;
    p_wanted       = FALSE;
    p_countdown    = 0;
    p_note         = PN_NONE;

    hardware.detect ();

    quick          = warm || settings.get (S_QUICKPOST);
    if (warm == FALSE)
    {
        if (settings.get (S_CHIME))
        {
            sound.chime ();
        }
    }

    ////////////////////////////////////////////////////////////////////////////////////
    //
    // every frame: keys, then the stage, then the picture
    //
    while (TRUE)
    {
        input.poll ();

        key            = input.get ();
        while (key    != KEY_NONE)
        {
            if (is_setup_key (key))
            {
                p_want   = POST_SETUP;
                p_wanted = TRUE;
            }
            else if (is_menu_key (key))
            {
                p_want   = POST_BOOTMENU;
                p_wanted = TRUE;
            }
            else if (is_escape_key (key))
            {
                escape   = TRUE;
            }
            else if (key == KEY_ENTER)
            {
                enter    = TRUE;
            }
            key        = input.get ();
        }

        //////////////////////////////////////////////////////////////////////////////
        //
        // the stages
        //
        switch (p_phase)
        {
            case POST_PHASE_LOGO:
                timer      = timer + 1;
                if (warm || (timer >= POST_LOGO_FRAMES))
                {
                    p_phase = POST_PHASE_MEMORY;
                    timer   = 0;
                    if (warm)
                    {
                        memtest.init (MEMTEST_QUICK);
                        memtest.skip ();
                        p_note  = PN_WARM;
                    }
                    else if (test_mode == MEMTEST_OFF)
                    {
                        memtest.init (MEMTEST_QUICK);
                        memtest.skip ();
                        p_note  = PN_DISABLED;
                    }
                    else
                    {
                        memtest.init (test_mode);
                        sound.buzz_start (MEMTEST_TICK_SPEED);
                    }
                }
                break;

            case POST_PHASE_MEMORY:
                if (memtest.state == MT_RUNNING)
                {
                    if (escape)
                    {
                        memtest.skip ();
                        p_note  = PN_SKIPPED;
                        escape  = FALSE;
                    }
                }
                if (memtest.state != MT_RUNNING)
                {
                    sound.buzz_stop ();
                    if (memtest.state == MT_FAILED)
                    {
                        p_errors = p_errors + 1;
                        sound.error_beep ();
                    }
                    p_phase    = POST_PHASE_DEVICES;
                    timer      = 0;
                    line_timer = 0;
                }
                break;

            case POST_PHASE_DEVICES:
                // a line at a time, unless nobody is waiting to see them
                line_timer = line_timer + 1;
                if (quick || p_wanted || (line_timer >= POST_LINE_FRAMES))
                {
                    line_timer = 0;
                    p_lines    = p_lines + 1;
                    if (quick || p_wanted)
                    {
                        p_lines = POST_DEVICE_LINES;
                    }
                }
                if (p_lines >= POST_DEVICE_LINES)
                {
                    p_phase    = POST_PHASE_DONE;
                    timer      = 0;
                }
                break;

            case POST_PHASE_DONE:
                timer          = timer + 1;
                if (timer     == POST_DONE_FRAMES)
                {
                    if (p_errors == 0)
                    {
                        sound.beep ();
                    }
                    else
                    {
                        p_phase = POST_PHASE_ERROR;
                    }
                    p_countdown = delay_seconds (settings.get (S_BOOTDELAY)) * 60;
                }
                if (timer      > POST_DONE_FRAMES)
                {
                    if (p_wanted)
                    {
                        // let "Entering SETUP ..." be read
                        if (timer > (POST_DONE_FRAMES + 12))
                        {
                            return p_want;
                        }
                    }
                    else if (p_countdown > 0)
                    {
                        p_countdown = p_countdown - 1;
                        if (p_countdown == 0)
                        {
                            return POST_BOOT;
                        }
                    }
                    else if (timer > (POST_DONE_FRAMES + 1))
                    {
                        return POST_BOOT;
                    }
                }
                break;

            case POST_PHASE_ERROR:
                // a failure stops POST until someone has seen it
                if (p_wanted)
                {
                    return p_want;
                }
                if (enter)
                {
                    return POST_BOOT;
                }
                break;
        }
        enter          = FALSE;

        //////////////////////////////////////////////////////////////////////////////
        //
        // the picture, and then whatever is left of the frame's cycles for the memory test
        //
        post_draw ();

        if ((p_phase == POST_PHASE_MEMORY) &&
            (memtest.state == MT_RUNNING))
        {
            memtest.step ();
        }

        end_frame ();
    }

    return POST_BOOT;
}
