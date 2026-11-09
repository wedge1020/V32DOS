////////////////////////////////////////////////////////////////////////////////////////
//
// post.c - POST: the power-on self test and its screen
//
// The stages (see bios.h): the logo and header for a moment; the memory test, with its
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
#define  ROW_CPU                 4
#define  ROW_MEMORY              5
#define  ROW_MEMORY_DETAIL       6       // blank unless the memory test failed
#define  ROW_DEVICES             7       // seven lines: rows 7-13, row 14 is left blank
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
void bios_post_memory_line (Bios *self, int row)
{
    int   buffer[64];
    Text  line;
    int   color    = COLOR_POST_BRIGHT;

    ui_text (0, row, "Memory Test", COLOR_POST_TEXT);
    ui_text (VALUE_COL - 2, row, ":", COLOR_POST_TEXT);

    text_init (&line, buffer);

    if (self->memtest.state == MT_FAILED)
    {
        text_str (&line, "FAILED at ");
        text_hex32 (&line, self->memtest.fail_address);
        ui_text   (VALUE_COL, row, text_text (&line), COLOR_BAD);

        text_init (&line, buffer);
        text_str (&line, "expected ");
        text_hex32 (&line, self->memtest.fail_expected);
        text_str (&line, ", found ");
        text_hex32 (&line, self->memtest.fail_found);
        ui_text   (VALUE_COL, row + 1, text_text (&line), COLOR_BAD);
        return;
    }

    text_decw (&line, memtest_kw (&self->memtest), 4);
    text_str (&line, "kW");

    if (self->memtest.state == MT_RUNNING)
    {
        ui_text (VALUE_COL, row, text_text (&line), color);
        return;
    }

    // finished (or not run)
    ui_text (VALUE_COL, row, text_text (&line), color);
    if (self->p_note     == PN_SKIPPED)
    {
        ui_text (VALUE_COL + 8, row, "(skipped)", COLOR_WARN);
    }
    else if (self->p_note == PN_DISABLED)
    {
        ui_text (VALUE_COL + 8, row, "(test disabled)", COLOR_WARN);
    }
    else if (self->p_note == PN_WARM)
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
void bios_post_device_lines (Bios *self, int row)
{
    int   buffer[80];
    Text  line;
    int   port     = 0;
    int   shown    = 0;
    int   order    = 0;
    int   device   = 0;
    int   first    = TRUE;

    // CART:
    if (self->p_lines > 0)
    {
        ui_text (0, row, "CART", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row, ":", COLOR_POST_TEXT);
        if (self->hardware.cart_present)
        {
            text_init (&line, buffer);
            text_str (&line, "Vircon32 Cartridge, ");
            if (self->hardware.cart_words >= 1024)
            {
                text_dec (&line, self->hardware.cart_words / 1024);
                text_str (&line, "kW ROM, ");
            }
            else
            {
                text_dec (&line, self->hardware.cart_words);
                text_str (&line, "W ROM, ");
            }
            text_dec (&line, self->hardware.cart_textures);
            text_str (&line, " tex, ");
            text_dec (&line, self->hardware.cart_sounds);
            text_str (&line, " snd");
            ui_text   (VALUE_COL, row, text_text (&line), COLOR_POST_BRIGHT);
        }
        else
        {
            ui_text (VALUE_COL, row, "None", COLOR_WARN);
        }
    }

    // MEM:
    if (self->p_lines > 1)
    {
        ui_text (0, row + 1, "MEM", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 1, ":", COLOR_POST_TEXT);
        if (self->p_spin_active == 0)
        {
            ui_text (VALUE_COL, row + 1, "Memory Card  spinning up ...", COLOR_WARN);
        }
        else if (self->hardware.card_present)
        {
            text_init (&line, buffer);
            text_str (&line, "Memory Card, ");
            text_dec (&line, MEMCARD_KWORDS);
            text_str (&line, "kW  ");
            if (self->hardware.card_blank)
            {
                text_str (&line, "[blank]");
            }
            else if (self->hardware.card_label[0] != 0)
            {
                text_add (&line, '[');
                text_str (&line, self->hardware.card_label);
                text_add (&line, ']');
            }
            else
            {
                text_str (&line, "[unlabeled]");
            }
            ui_text (VALUE_COL, row + 1, text_text (&line), COLOR_POST_BRIGHT);
        }
        else
        {
            ui_text (VALUE_COL, row + 1, "None", COLOR_WARN);
        }
    }

    // BIOS: the V32DOS kernel in this BIOS's ROM
    if (self->p_lines > 2)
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
    if (self->p_lines > 3)
    {
        ui_text (0, row + 3, "Gamepads", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 3, ":", COLOR_POST_TEXT);
        for (port  = 0;
             port <  4;
             port  = port + 1)
        {
            text_init (&line, buffer);
            text_dec (&line, port + 1);
            text_add (&line, ':');
            if (self->hardware.pad_present[port] == FALSE)
            {
                text_str (&line, "--");
                ui_text  (VALUE_COL + (port * 8), row + 3, text_text (&line), COLOR_GREY);
            }
            else if (settings_get (&self->settings, S_KBD) && (settings_get (&self->settings, S_KBDPORT) == port))
            {
                text_str (&line, "Kbd");
                ui_text  (VALUE_COL + (port * 8), row + 3, text_text (&line), COLOR_POST_HINT);
            }
            else
            {
                text_str (&line, "Pad");
                ui_text  (VALUE_COL + (port * 8), row + 3, text_text (&line), COLOR_POST_BRIGHT);
            }
        }
    }

    // the keyboard
    if (self->p_lines > 4)
    {
        ui_text (0, row + 4, "Keyboard", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 4, ":", COLOR_POST_TEXT);
        if (settings_get (&self->settings, S_KBD) == 0)
        {
            ui_text (VALUE_COL, row + 4, "Disabled in SETUP", COLOR_GREY);
        }
        else
        {
            text_init (&line, buffer);
            text_str (&line, "v32io, Gamepad ");
            text_dec (&line, settings_get (&self->settings, S_KBDPORT) + 1);
            text_str (&line, ": ");
            if (self->hardware.pad_present[settings_get (&self->settings, S_KBDPORT)])
            {
                text_str (&line, "found");
                ui_text  (VALUE_COL, row + 4, text_text (&line), COLOR_POST_BRIGHT);
            }
            else
            {
                text_str (&line, "not found");
                ui_text  (VALUE_COL, row + 4, text_text (&line), COLOR_WARN);
            }
        }
    }

    // the v32dev mailbox and its host disks
    if (self->p_lines > 6)
    {
        hostdev_probe (&self->host);
        text_init (&line, buffer);
        shown       = hostdev_summary (&self->host, &line);
        ui_text (0, row + 6, "v32dev", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 6, ":", COLOR_POST_TEXT);
        if (self->p_spin_active == 5)
        {
            ui_text (VALUE_COL, row + 6, "waiting for the host ...", COLOR_WARN);
        }
        else if (self->p_spin_active >= 1)
        {
            text_init (&line, buffer);
            text_str (&line, "Disk ");
            text_dec (&line, self->p_spin_active);
            text_str (&line, "  spinning up ...");
            ui_text (VALUE_COL, row + 6, text_text (&line), COLOR_WARN);
        }
        else if (shown == 0)
        {
            ui_text (VALUE_COL, row + 6, text_text (&line), COLOR_GREY);
        }
        else if (shown == 1)
        {
            ui_text (VALUE_COL, row + 6, text_text (&line), COLOR_WARN);
        }
        else
        {
            ui_text (VALUE_COL, row + 6, text_text (&line), COLOR_POST_BRIGHT);
        }
        shown       = 0;
    }

    // the boot order
    if (self->p_lines > 5)
    {
        ui_text (0, row + 5, "Boot Order", COLOR_POST_TEXT);
        ui_text (VALUE_COL - 2, row + 5, ":", COLOR_POST_TEXT);
        text_init (&line, buffer);
        for (order  = 0;
             order <  BOOT_SLOTS;
             order  = order + 1)
        {
            device  = settings_get (&self->settings, boot_setting (order));
            if (device != DEV_NONE)
            {
                if (first == FALSE)
                {
                    text_str (&line, ", ");
                }
                text_str (&line, setting_choice_text (S_BOOT1, device));
                first   = FALSE;
                shown   = shown + 1;
            }
        }
        if (shown == 0)
        {
            text_str (&line, "none (all disabled)");
            ui_text  (VALUE_COL, row + 5, text_text (&line), COLOR_WARN);
        }
        else
        {
            ui_text  (VALUE_COL, row + 5, text_text (&line), COLOR_POST_BRIGHT);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// post_draw(): the whole POST screen for the state POST is in
//
void bios_post_draw (Bios *self)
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
    text_init (&line, buffer);
    text_str (&line, BIOS_NAME);
    text_str (&line, " v");
    text_str (&line, BIOS_VERSION);
    text_str (&line, " - Vircon32 Compatible BIOS");
    ui_text     (12, ROW_TITLE, text_text (&line), COLOR_POST_BRIGHT);
    ui_text     (12, ROW_TITLE + 1, BIOS_COPYRIGHT, COLOR_POST_TEXT);
    text_init (&line, buffer);
    text_str (&line, "BIOS date ");
    text_str (&line, BIOS_DATE);
    ui_text     (12, ROW_TITLE + 2, text_text (&line), COLOR_GREY);
    ui_wordmark (493, 44, 0.5);

    // the processor
    ui_text (0, ROW_CPU, "Main Processor", COLOR_POST_TEXT);
    ui_text (VALUE_COL - 2, ROW_CPU, ":", COLOR_POST_TEXT);
    text_init (&line, buffer);
    text_str (&line, "V32 CPU @ ");
    text_dec (&line, CPU_MHZ);
    text_str (&line, " MHz, 32-bit");
    ui_text   (VALUE_COL, ROW_CPU, text_text (&line), COLOR_POST_BRIGHT);

    // the memory test is shown from the moment it starts
    if (self->p_phase >= POST_PHASE_MEMORY)
    {
        bios_post_memory_line (self, ROW_MEMORY);
    }

    // the devices
    if (self->p_phase >= POST_PHASE_DEVICES)
    {
        bios_post_device_lines (self, ROW_DEVICES);
    }

    // the hint, and the line under it that says what is happening
    ui_text (1, ROW_HINT, "Press DEL or CTRL+S to enter SETUP, F8 or CTRL+B for Boot Menu", COLOR_POST_HINT);

    if (self->p_wanted)
    {
        if (self->p_want == POST_SETUP)
        {
            ui_text (1, ROW_STATUS, "Entering SETUP ...", COLOR_POST_BRIGHT);
        }
        else
        {
            ui_text (1, ROW_STATUS, "Entering Boot Menu ...", COLOR_POST_BRIGHT);
        }
        if (self->p_phase == POST_PHASE_MEMORY)
        {
            ui_text (24, ROW_STATUS, "(after the memory test: ESC skips it)", COLOR_GREY);
        }
    }
    else if (self->p_phase == POST_PHASE_ERROR)
    {
        ui_text (1, ROW_STATUS, "Press ENTER to continue, DEL to enter SETUP", COLOR_WARN);
    }
    else if (self->p_phase == POST_PHASE_MEMORY)
    {
        ui_text (1, ROW_STATUS, "Press ESC to skip memory test", COLOR_POST_TEXT);
    }
    else if ((self->p_phase == POST_PHASE_DONE) && (self->p_countdown > 0))
    {
        // "Booting from CART: in 3 ..." -- the first device that is enabled
        for (order = BOOT_SLOTS - 1; order >= 0; order = order - 1)
        {
            if (settings_get (&self->settings, boot_setting (order)) != DEV_NONE)
            {
                device = settings_get (&self->settings, boot_setting (order));
            }
        }
        seconds     = (self->p_countdown + 59) / 60;
        text_init (&line, buffer);
        text_str (&line, "Booting from ");
        text_str (&line, setting_choice_text (S_BOOT1, device));
        text_str (&line, " in ");
        text_dec (&line, seconds);
        text_str (&line, " ...");
        ui_text     (1, ROW_STATUS, text_text (&line), COLOR_POST_BRIGHT);
    }

    // the BIOS id string, as at the bottom of every award of this kind
    ui_text (0, ROW_ID, BIOS_ID_STRING, COLOR_GREY);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// spin(): the hard drives of the device list spin up one after the other. When the list has
// shown the memory card's line, the card spins up (the UP cell of the HDD sound, about a
// second) and the list waits; when it has shown the v32dev line, each host disk that is
// ready does the same, in channel order. TRUE while one is spinning: the lines wait. A
// device that is not there is not spun; with the sound off in SETUP nothing waits.
//
static void bios_post_spin_start (Bios *self, int device)
{
    sound_hdd_spinup (&self->sound);
    self->p_spin_active  = device;
    self->p_spin_until   = self->sound.hdd_up_until;
}

static int bios_post_spin (Bios *self)
{
    int  now       = get_frame_counter ();
    int  c         = 0;

    if (settings_get (&self->settings, S_HDD) == 0)
    {
        return FALSE;
    }
    if (self->p_spin_active >= 0)
    {
        if ((now - self->p_spin_until) < 0)
        {
            return TRUE;
        }
        self->p_spin_active = -1;                      // up to speed, ready
    }
    if ((self->p_spin_next == 0) && (self->p_lines >= 2))
    {
        self->p_spin_next   = 1;
        if (self->hardware.card_present)
        {
            bios_post_spin_start (self, 0);
            return TRUE;
        }
    }
    if ((self->p_spin_next >= 1) && (self->p_spin_next <= HD_CHANNELS) && (self->p_lines >= POST_DEVICE_LINES))
    {
        hostdev_probe (&self->host);
        if (self->host.live && (self->p_spin_waited == FALSE) && (self->p_spin_next == 1) &&
            (hostdev_disk (&self->host) < 0))
        {
            // an emulator is keeping the mailbox but no host has a disk up yet: give it a moment
            self->p_spin_waited = TRUE;
            self->p_spin_active = 5;
            self->p_spin_until  = now + POST_HOST_WAIT;
            return TRUE;
        }
        while ((self->p_spin_next <= HD_CHANNELS) && (hostdev_is_disk (&self->host, self->p_spin_next - 1) == FALSE))
        {
            self->p_spin_next = self->p_spin_next + 1;
        }
        if (self->p_spin_next <= HD_CHANNELS)
        {
            c                 = self->p_spin_next;
            self->p_spin_next = self->p_spin_next + 1;
            bios_post_spin_start (self, c);
            return TRUE;
        }
        self->p_spin_next   = HD_CHANNELS + 1;
    }
    return FALSE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// post(): run POST. Returns what the user asked for: POST_SETUP, POST_BOOTMENU, or
// POST_BOOT for neither.
//
int bios_post (Bios *self)
{
    int    key         = 0;
    int    escape      = FALSE;
    int    spinning    = FALSE;
    int    advanced    = FALSE;
    int    enter       = FALSE;
    int    timer       = 0;
    int    line_timer  = 0;
    int    quick       = FALSE;
    int    test_mode   = settings_get (&self->settings, S_MEMTEST);

    self->p_phase        = POST_PHASE_LOGO;
    self->p_lines        = 0;
    self->p_errors       = 0;
    self->p_want         = POST_BOOT;
    self->p_wanted       = FALSE;
    self->p_countdown    = 0;
    self->p_note         = PN_NONE;

    hardware_detect (&self->hardware);

    quick          = self->warm || settings_get (&self->settings, S_QUICKPOST);
    if (self->warm == FALSE)
    {
        if (settings_get (&self->settings, S_CHIME))
        {
            sound_chime (&self->sound);
        }
        if (quick)
        {
            sound_hdd_spinup (&self->sound);          // no list to wait for: one spin-up for the lot
        }
    }
    self->p_spin_next    = 0;
    self->p_spin_active  = -1;
    self->p_spin_until   = 0;
    self->p_spin_waited  = FALSE;

    ////////////////////////////////////////////////////////////////////////////////////
    //
    // every frame: keys, then the stage, then the picture
    //
    while (TRUE)
    {
        input_poll (&self->input);

        key            = input_get (&self->input);
        while (key    != KEY_NONE)
        {
            if (is_setup_key (key))
            {
                self->p_want   = POST_SETUP;
                self->p_wanted = TRUE;
            }
            else if (is_menu_key (key))
            {
                self->p_want   = POST_BOOTMENU;
                self->p_wanted = TRUE;
            }
            else if (is_escape_key (key))
            {
                escape   = TRUE;
            }
            else if (key == KEY_ENTER)
            {
                enter    = TRUE;
            }
            key        = input_get (&self->input);
        }

        //////////////////////////////////////////////////////////////////////////////
        //
        // the stages
        //
        switch (self->p_phase)
        {
            case POST_PHASE_LOGO:
                timer      = timer + 1;
                if (self->warm || (timer >= POST_LOGO_FRAMES))
                {
                    self->p_phase = POST_PHASE_MEMORY;
                    timer   = 0;
                    if (self->warm)
                    {
                        memtest_init (&self->memtest, MEMTEST_QUICK);
                        memtest_skip (&self->memtest);
                        self->p_note  = PN_WARM;
                    }
                    else if (test_mode == MEMTEST_OFF)
                    {
                        memtest_init (&self->memtest, MEMTEST_QUICK);
                        memtest_skip (&self->memtest);
                        self->p_note  = PN_DISABLED;
                    }
                    else
                    {
                        memtest_init (&self->memtest, test_mode);
                        sound_buzz_start (&self->sound, MEMTEST_TICK_SPEED);
                    }
                }
                break;

            case POST_PHASE_MEMORY:
                if (self->memtest.state == MT_RUNNING)
                {
                    if (escape)
                    {
                        memtest_skip (&self->memtest);
                        self->p_note  = PN_SKIPPED;
                        escape  = FALSE;
                    }
                }
                if (self->memtest.state != MT_RUNNING)
                {
                    sound_buzz_stop (&self->sound);
                    if (self->memtest.state == MT_FAILED)
                    {
                        self->p_errors = self->p_errors + 1;
                        sound_error_beep (&self->sound);
                    }
                    self->p_phase    = POST_PHASE_DEVICES;
                    timer      = 0;
                    line_timer = 0;
                }
                break;

            case POST_PHASE_DEVICES:
                // a line at a time, unless nobody is waiting to see them; the memory card and each v32dev
                // disk spin up in turn, and the list waits for each one
                spinning   = FALSE;
                advanced   = FALSE;
                if ((quick == FALSE) && (self->p_wanted == FALSE))
                {
                    spinning = bios_post_spin (self);
                }
                line_timer = line_timer + 1;
                if (spinning)
                {
                    line_timer = 0;
                }
                else if (quick || self->p_wanted || (line_timer >= POST_LINE_FRAMES))
                {
                    line_timer = 0;
                    self->p_lines    = self->p_lines + 1;
                    advanced   = TRUE;
                    if (quick || self->p_wanted)
                    {
                        self->p_lines = POST_DEVICE_LINES;
                    }
                }
                // (the frame the last line appears is not the last: the host disks spin up after it)
                if ((self->p_lines >= POST_DEVICE_LINES) && (spinning == FALSE) &&
                    ((advanced == FALSE) || quick || self->p_wanted))
                {
                    self->p_phase    = POST_PHASE_DONE;
                    timer      = 0;
                }
                break;

            case POST_PHASE_DONE:
                timer          = timer + 1;
                if (timer     == POST_DONE_FRAMES)
                {
                    if (self->p_errors == 0)
                    {
                        sound_beep (&self->sound);
                    }
                    else
                    {
                        self->p_phase = POST_PHASE_ERROR;
                    }
                    self->p_countdown = delay_seconds (settings_get (&self->settings, S_BOOTDELAY)) * 60;
                }
                if (timer      > POST_DONE_FRAMES)
                {
                    if (self->p_wanted)
                    {
                        // let "Entering SETUP ..." be read
                        if (timer > (POST_DONE_FRAMES + 12))
                        {
                            return self->p_want;
                        }
                    }
                    else if (self->p_countdown > 0)
                    {
                        self->p_countdown = self->p_countdown - 1;
                        if (self->p_countdown == 0)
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
                if (self->p_wanted)
                {
                    return self->p_want;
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
        bios_post_draw (self);

        if ((self->p_phase == POST_PHASE_MEMORY) &&
            (self->memtest.state == MT_RUNNING))
        {
            memtest_step (&self->memtest);
        }

        end_frame ();
    }

    return POST_BOOT;
}
