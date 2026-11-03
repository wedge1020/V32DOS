////////////////////////////////////////////////////////////////////////////////////////
//
// setup.c - the SETUP utility
//
// The main menu has two columns of entries; the first five open a page of settings, the
// others are the monitor, the input test, the defaults and the exits. Everything is
// drawn from scratch every frame. Changes are made to the live settings at once (so
// that the effect of a volume or a key repeat rate can be felt), and exiting without
// saving puts the original ones back.
//
//   cursor keys   move             ENTER          select, or open the list of choices
//   LEFT/RIGHT, + / -   change     ESC, BACKSPACE back
//   F6 / F7       failsafe / optimized defaults    F10   save and exit
//
// "Save" writes the settings to the settings block of a partitioned V32DOS memory card
// (docs/BOOT.md), where the BIOS reads them at power-on; with any other card, or none, they
// live in RAM and last until the console is turned off.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  PAGE_STANDARD           0
#define  PAGE_ADVANCED           1
#define  PAGE_BOOT               2
#define  PAGE_SOUND              3
#define  PAGE_PERIPHERALS        4
#define  PAGE_MONITOR            5
#define  PAGE_HOSTDEV            6
#define  PAGE_INPUT_TEST         7

#define  MENU_ITEMS              12
#define  MENU_LEFT_ITEMS         5
#define  MENU_FAILSAFE           8
#define  MENU_OPTIMIZED          9
#define  MENU_SAVE_EXIT          10
#define  MENU_DISCARD_EXIT       11

#define  SETUP_STAY              0
#define  SETUP_SAVE              1
#define  SETUP_DISCARD           2

#define  KEY_Y                   121
#define  KEY_N                   110

static int *menu_name (int item)
{
    switch (item)
    {
        case 0:  return "Standard Features";
        case 1:  return "Advanced BIOS Features";
        case 2:  return "Boot Devices";
        case 3:  return "Sound Settings";
        case 4:  return "Integrated Peripherals";
        case 5:  return "Hardware Monitor";
        case 6:  return "v32dev Host Disks";
        case 7:  return "Input Device Test";
        case 8:  return "Load Failsafe Defaults";
        case 9:  return "Load Optimized Defaults";
        case 10: return "Save & Exit Setup";
        case 11: return "Exit Without Saving";
    }
    return "";
}

static int *menu_help (int item)
{
    switch (item)
    {
        case 0:  return "Date, time and what is plugged in";
        case 1:  return "Power-on self test and memory test options";
        case 2:  return "Choose the devices to boot from and their order";
        case 3:  return "Volume, POST beep and the memory test tick";
        case 4:  return "Keyboard and gamepad options";
        case 5:  return "Console status: clocks, memory, devices";
        case 6:  return "The v32dev mailbox: host disks, their layout and boot image";
        case 7:  return "See what the keyboard and gamepads are sending";
        case 8:  return "Load the safest settings: full test, no sounds";
        case 9:  return "Load the settings this BIOS recommends";
        case 10: return "Keep the changes and restart";
        case 11: return "Throw the changes away and restart";
    }
    return "";
}

static int *page_title (int page)
{
    switch (page)
    {
        case PAGE_STANDARD:    return "Standard Features";
        case PAGE_ADVANCED:    return "Advanced BIOS Features";
        case PAGE_BOOT:        return "Boot Devices";
        case PAGE_SOUND:       return "Sound Settings";
        case PAGE_PERIPHERALS: return "Integrated Peripherals";
        case PAGE_MONITOR:     return "Hardware Monitor";
        case PAGE_HOSTDEV:     return "v32dev Host Disks";
        case PAGE_INPUT_TEST:  return "Input Device Test";
    }
    return "";
}

static int page_count (int page)
{
    switch (page)
    {
        case PAGE_STANDARD:    return 2;
        case PAGE_ADVANCED:    return 3;
        case PAGE_BOOT:        return BOOT_SLOTS;
        case PAGE_SOUND:       return 5;
        case PAGE_PERIPHERALS: return 4;
    }
    return 0;
}

static int page_setting (int page, int index)
{
    switch (page)
    {
        case PAGE_STANDARD:
            if (index == 0) { return S_TIMEFMT; }
            return S_DATEFMT;
        case PAGE_ADVANCED:
            if (index == 0) { return S_QUICKPOST; }
            if (index == 1) { return S_MEMTEST; }
            return S_BOOTDELAY;
        case PAGE_BOOT:
            return boot_setting (index);
        case PAGE_SOUND:
            if (index == 0) { return S_VOLUME; }
            if (index == 1) { return S_BEEP; }
            if (index == 2) { return S_TICK; }
            if (index == 3) { return S_CHIME; }
            return S_HDD;
        case PAGE_PERIPHERALS:
            if (index == 0) { return S_KBD; }
            if (index == 1) { return S_KBDPORT; }
            if (index == 2) { return S_PADNAV; }
            return S_REPEAT;
    }
    return 0;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the frame every SETUP screen shares
//
static void setup_screen (int *title, int *help, int *footer)
{
    ui_begin ();
    ui_clear (COLOR_BG);
    ui_center (0, "V32BIOS SETUP UTILITY", COLOR_TITLE);
    ui_center (1, title, COLOR_DIM);
    ui_frame (2, 2, 60, 11, COLOR_FRAME);
    ui_frame (2, 13, 60, 4, COLOR_FRAME);
    ui_lines (3, 14, help, COLOR_TEXT);
    ui_center (17, footer, COLOR_DIM);
}

// what "save" means just now: onto the memory card if it has a settings block, else to RAM
static int *save_question (Bios *b)
{
    hardware_detect_card (&b->hardware);
    if (b->hardware.card_parted)
    {
        return "SAVE to the memory card and exit?";
    }
    return "SAVE to RAM and exit?";
}

// a Y/N question in a box; returns TRUE for Y or ENTER
static int setup_confirm (Bios *b, int *question)
{
    int   key      = 0;
    int   width    = ui_length (question) + 8;

    input_flush (&b->input);
    while (TRUE)
    {
        bios_new_frame (b);

        key        = menu_key (input_get (&b->input));
        while (key != KEY_NONE)
        {
            if ((key == KEY_Y) || (key == 89) || (key == KEY_ENTER))
            {
                return TRUE;
            }
            if ((key == KEY_N) || (key == 78) || (key == KEY_ESCAPE))
            {
                return FALSE;
            }
            key    = menu_key (input_get (&b->input));
        }

        ui_clear  (COLOR_BG_DEEP);
        ui_cells  ((COLS - width) / 2, 6, width, 5, COLOR_BAR);
        ui_frame  ((COLS - width) / 2, 6, width, 5, COLOR_TEXT);
        ui_center (8, question, COLOR_TEXT);
        ui_center (9, "[Y] Yes     [N] No", COLOR_VALUE);
        end_frame ();
    }
    return FALSE;
}

// settings changed live take effect at once
static void setup_apply (Bios *b)
{
    input_configure (&b->input, &b->settings);
    sound_apply (&b->sound, &b->settings);
}

static void setup_load_defaults (Bios *b, int which)
{
    settings_load_defaults (&b->settings, which);
    setup_apply (b);
}

// the same, with more rows for the page itself (`rows` inner rows) and one line of help
static void setup_screen_tall (int *title, int *help, int *footer, int rows)
{
    ui_begin ();
    ui_clear (COLOR_BG);
    ui_center (0, "V32BIOS SETUP UTILITY", COLOR_TITLE);
    ui_center (1, title, COLOR_DIM);
    ui_frame (2, 2, 60, rows + 2, COLOR_FRAME);
    ui_frame (2, rows + 4, 60, 3, COLOR_FRAME);
    ui_text (3, rows + 5, help, COLOR_TEXT);
    ui_center (17, footer, COLOR_DIM);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the pages of settings
//
static int setup_settings_page (Bios *b, int page)
{
    int   buffer[80];
    Text  line;
    int   count    = page_count (page);
    int   cursor   = 0;
    int   key      = 0;
    int   index    = 0;
    int   id       = 0;
    int   row      = 0;
    int   popup    = FALSE;
    int   choice   = 0;
    int   choices  = 0;
    int   top      = 0;
    int   x        = 0;
    int   row_color = 0;

    input_flush (&b->input);
    while (TRUE)
    {
        bios_new_frame (b);
        clock_read (&b->clock);
        id         = page_setting (page, cursor);

        key        = menu_key (input_get (&b->input));
        while (key != KEY_NONE)
        {
            if (popup)
            {
                if (key == KEY_UP)
                {
                    choice = (choice + choices - 1) % choices;
                }
                else if (key == KEY_DOWN)
                {
                    choice = (choice + 1) % choices;
                }
                else if (key == KEY_ENTER)
                {
                    settings_set (&b->settings, id, choice);
                    setup_apply (b);
                    popup  = FALSE;
                }
                else if (key == KEY_ESCAPE)
                {
                    popup  = FALSE;
                }
            }
            else if (key == KEY_UP)
            {
                cursor = (cursor + count - 1) % count;
            }
            else if (key == KEY_DOWN)
            {
                cursor = (cursor + 1) % count;
            }
            else if ((key == KEY_LEFT) || (key == KEY_MINUS))
            {
                settings_change (&b->settings, id, -1);
                setup_apply (b);
            }
            else if ((key == KEY_RIGHT) || (key == KEY_PLUS))
            {
                settings_change (&b->settings, id, 1);
                setup_apply (b);
            }
            else if (key == KEY_ENTER)
            {
                popup   = TRUE;
                choices = setting_choices (id);
                choice  = settings_get (&b->settings, id);
            }
            else if (key == KEY_ESCAPE)
            {
                return SETUP_STAY;
            }
            else if (key == KEY_F10)
            {
                return SETUP_SAVE;
            }
            else if (key == KEY_F6)
            {
                if (setup_confirm (b, "Load Failsafe Defaults?"))
                {
                    setup_load_defaults (b, DEFAULTS_FAILSAFE);
                }
            }
            else if (key == KEY_F7)
            {
                if (setup_confirm (b, "Load Optimized Defaults?"))
                {
                    setup_load_defaults (b, DEFAULTS_OPTIMIZED);
                }
            }
            id     = page_setting (page, cursor);
            key    = menu_key (input_get (&b->input));
        }

        setup_screen (page_title (page), setting_help (id),
                      "UP/DOWN Move  +/- Change  ENTER List  ESC/BKSP Back  F10 Save");

        row        = 4;

        // the standard page begins with the clock
        if (page == PAGE_STANDARD)
        {
            text_init (&line, buffer);
            clock_date_text (&b->clock, settings_get (&b->settings, S_DATEFMT), &line);
            ui_text (4, 3, "Date", COLOR_TEXT);
            ui_text (24, 3, weekday_name (b->clock.weekday), COLOR_DIM);
            ui_text (30, 3, text_text (&line), COLOR_VALUE);
            text_init (&line, buffer);
            clock_time_text (&b->clock, settings_get (&b->settings, S_TIMEFMT), &line);
            ui_text (4, 4, "Time", COLOR_TEXT);
            ui_text (30, 4, text_text (&line), COLOR_VALUE);
            row    = 6;                // the two formats; row 8 stays blank, then the v32dev status
        }

        for (index = 0; index < count; index = index + 1)
        {
            id     = page_setting (page, index);
            text_init (&line, buffer);
            text_str (&line, setting_choice_text (id, settings_get (&b->settings, id)));

            if (index == cursor)
            {
                ui_cells (3, row + index, 58, 1, COLOR_BAR);
            }
            ui_text (4, row + index, setting_name (id), COLOR_TEXT);
            ui_text (40, row + index, text_text (&line), COLOR_VALUE);
        }

        if (page == PAGE_STANDARD)
        {
            hostdev_probe (&b->host);
            text_init (&line, buffer);
            row_color = hostdev_summary (&b->host, &line);
            ui_text (4, 9, "v32dev", COLOR_TEXT);
            ui_text (24, 9, text_text (&line), row_color == 2 ? COLOR_OK : (row_color == 1 ? COLOR_WARN : COLOR_GREY));
            ui_text (4, 10, "Cartridge", COLOR_TEXT);
            if (b->hardware.cart_present)
            {
                ui_text (24, 10, "Present", COLOR_OK);
            }
            else
            {
                ui_text (24, 10, "None", COLOR_WARN);
            }
            ui_text (4, 11, "Memory Card", COLOR_TEXT);
            if (b->hardware.card_present)
            {
                ui_text (24, 11, "Present", COLOR_OK);
            }
            else
            {
                ui_text (24, 11, "None", COLOR_WARN);
            }
            ui_text (40, 10, "Base Memory", COLOR_TEXT);
            ui_text (40, 11, "4096 kW", COLOR_VALUE);
        }

        // the list of choices
        if (popup)
        {
            id     = page_setting (page, cursor);
            top    = row + cursor + 1;
            if ((top + choices + 2) > 13)
            {
                top = 13 - (choices + 2);
            }
            x      = 36;
            ui_cells (x, top, 20, choices + 2, COLOR_BG_DEEP);
            ui_frame (x, top, 20, choices + 2, COLOR_FRAME);
            for (index = 0; index < choices; index = index + 1)
            {
                if (index == choice)
                {
                    ui_bar (x + 1, top + 1 + index, 18, setting_choice_text (id, index), COLOR_BAR_TEXT, COLOR_BAR);
                }
                else
                {
                    ui_text (x + 1, top + 1 + index, setting_choice_text (id, index), COLOR_TEXT);
                }
            }
        }

        end_frame ();
    }
    return SETUP_STAY;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the hardware monitor
//
static void monitor_row (int row, int *name, Text *value, int color)
{
    ui_text (4, row, name, COLOR_TEXT);
    ui_text (20, row, text_text (value), color);   // names are 14 characters at most
}

static void setup_monitor (Bios *b)
{
    int   buffer[80];
    Text  line;
    int   key      = 0;
    int   port     = 0;
    int   secs     = 0;

    input_flush (&b->input);
    while (TRUE)
    {
        bios_new_frame (b);
        clock_read (&b->clock);
        hardware_detect (&b->hardware);

        key        = menu_key (input_get (&b->input));
        while (key != KEY_NONE)
        {
            if (key == KEY_ESCAPE)
            {
                return;
            }
            key    = menu_key (input_get (&b->input));
        }

        hostdev_probe (&b->host);
        setup_screen_tall (page_title (PAGE_MONITOR), "Live status of the console", "ESC/BKSP Back", 10);

        text_init (&line, buffer);
        text_dec (&line, CPU_MHZ);
        text_str (&line, " MHz  (250000 cycles/frame)");
        monitor_row (3, "Main Processor", &line, COLOR_VALUE);

        text_init (&line, buffer);
        text_dec (&line, get_cycle_counter ());
        text_str (&line, " cycles used this frame");
        monitor_row (4, "Frame Load", &line, COLOR_VALUE);

        secs       = get_frame_counter () / 60;
        text_init (&line, buffer);
        text_dec (&line, secs / 60);
        text_add (&line, ':');
        text_dec2 (&line, secs % 60);
        text_str (&line, "   (frame ");
        text_dec (&line, get_frame_counter ());
        text_add (&line, ')');
        monitor_row (5, "Uptime", &line, COLOR_VALUE);

        text_init (&line, buffer);
        text_str (&line, "4096 kW  0x00000000 - 0x003FFFFF");
        monitor_row (6, "RAM", &line, COLOR_VALUE);

        text_init (&line, buffer);
        text_str (&line, BIOS_NAME);
        text_add (&line, ' ');
        text_str (&line, BIOS_VERSION);
        text_str (&line, "  (ROM at 0x10000000)");
        monitor_row (7, "BIOS", &line, COLOR_VALUE);

        text_init (&line, buffer);
        if (b->hardware.cart_present)
        {
            text_dec (&line, b->hardware.cart_words);
            text_str (&line, " words, ");
            text_dec (&line, b->hardware.cart_textures);
            text_str (&line, " tex, ");
            text_dec (&line, b->hardware.cart_sounds);
            text_str (&line, " snd");
        }
        else
        {
            text_str (&line, "not present");
        }
        monitor_row (8, "Cartridge", &line, COLOR_VALUE);

        text_init (&line, buffer);
        if (b->hardware.card_present)
        {
            text_dec (&line, MEMCARD_KWORDS);
            text_str (&line, "kW  ");
            if (b->hardware.card_blank)
            {
                text_str (&line, "[blank]");
            }
            else
            {
                text_add (&line, '[');
                text_str (&line, b->hardware.card_label);
                text_add (&line, ']');
            }
            if (b->hardware.card_parted)
            {
                text_str (&line, "  partitioned");
                if (b->hardware.card_image)
                {
                    text_str (&line, ", boot image");
                }
            }
        }
        else
        {
            text_str (&line, "not present");
        }
        monitor_row (9, "Memory Card", &line, COLOR_VALUE);

        text_init (&line, buffer);
        for (port = 0; port < 4; port = port + 1)
        {
            text_dec (&line, port + 1);
            text_add (&line, ':');
            if (b->hardware.pad_present[port])
            {
                text_str (&line, "yes  ");
            }
            else
            {
                text_str (&line, "--   ");
            }
        }
        monitor_row (10, "Gamepads", &line, COLOR_VALUE);

        text_init (&line, buffer);
        clock_date_text (&b->clock, settings_get (&b->settings, S_DATEFMT), &line);
        text_str (&line, "  ");
        clock_time_text (&b->clock, settings_get (&b->settings, S_TIMEFMT), &line);
        monitor_row (11, "Date / Time", &line, COLOR_VALUE);

        text_init (&line, buffer);
        port       = hostdev_summary (&b->host, &line);
        monitor_row (12, "v32dev", &line, port == 2 ? COLOR_OK : (port == 1 ? COLOR_WARN : COLOR_GREY));

        end_frame ();
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the v32dev host disks: the mailbox, its four channels, and the layout of the disk on the
// one selected (read from the host when it is selected, and again with ENTER). Read only.
//
static void setup_hostdev_channel (Bios *b, int c, Text *line)
{
    HostDev *h      = &b->host;
    int      class  = h->type[c] >> 24;

    if (h->state[c] == HD_NONE)
    {
        text_str (line, "--");
        return;
    }
    if (h->state[c] == HD_NOHOST)
    {
        text_str (line, "not served by a host");
        return;
    }
    if (class      == HD_CLASS_BLOCK)
    {
        if (h->flags[c] & HD_FLAG_BYTES)
        {
            text_str (line, "disk, byte mode (not usable)");
            return;
        }
        text_str (line, "disk ");
        text_dec (line, h->sectors[c] * h->sector_words[c]);
        text_str (line, " words (");
        text_dec (line, h->sectors[c]);
        text_str (line, " x ");
        text_dec (line, h->sector_words[c]);
        text_add (line, ')');
        if (h->flags[c] & HD_FLAG_RDONLY)
        {
            text_str (line, " ro");
        }
        return;
    }
    if (class      == 2)
    {
        text_str (line, "serial (not used by the BIOS)");
        return;
    }
    text_str (line, "device of class ");
    text_dec (line, class);
}

static void setup_hostdev (Bios *b)
{
    HostDev *h      = &b->host;
    int   buffer[80];
    Text  line;
    int   info[HL_INFO_WORDS];
    int   key      = 0;
    int   cursor   = 0;
    int   c        = 0;
    int   want     = TRUE;            // read the layout of the selected channel
    int   have     = FALSE;
    int   k        = 0;
    int   color    = 0;

    input_flush (&b->input);
    while (TRUE)
    {
        bios_new_frame (b);
        hostdev_probe (h);

        key        = menu_key (input_get (&b->input));
        while (key != KEY_NONE)
        {
            if (key == KEY_ESCAPE)
            {
                return;
            }
            if (key == KEY_UP)
            {
                cursor = (cursor + HD_CHANNELS - 1) % HD_CHANNELS;
                want   = TRUE;
            }
            else if (key == KEY_DOWN)
            {
                cursor = (cursor + 1) % HD_CHANNELS;
                want   = TRUE;
            }
            else if ((key == KEY_ENTER) || (key == KEY_F5))
            {
                want   = TRUE;
            }
            key    = menu_key (input_get (&b->input));
        }

        if (want)
        {
            want   = FALSE;
            have   = FALSE;
            if (hostdev_is_disk (h, cursor))
            {
                hostdev_layout (b, cursor, info);
                have   = TRUE;
            }
        }

        setup_screen ("v32dev Host Disks", "The mailbox in the last 16384 words of the memory card",
                      "UP/DOWN Channel  ENTER Read the disk again  ESC/BKSP Back");

        text_init (&line, buffer);
        color      = hostdev_summary (h, &line);
        ui_text (4, 3, "Mailbox", COLOR_TEXT);
        ui_text (16, 3, text_text (&line), color == 2 ? COLOR_OK : (color == 1 ? COLOR_WARN : COLOR_GREY));

        for (c = 0; c < HD_CHANNELS; c = c + 1)
        {
            if (c == cursor)
            {
                ui_cells (3, 4 + c, 58, 1, COLOR_BAR);
            }
            text_init (&line, buffer);
            text_str (&line, "Channel ");
            text_dec (&line, c);
            ui_text (4, 4 + c, text_text (&line), COLOR_TEXT);
            text_init (&line, buffer);
            setup_hostdev_channel (b, c, &line);
            ui_text (16, 4 + c, text_text (&line), h->state[c] == HD_READY ? COLOR_VALUE : COLOR_GREY);
        }

        ui_text (4, 9, "Layout", COLOR_TEXT);
        ui_text (4, 10, "Volumes", COLOR_TEXT);
        ui_text (4, 11, "Boot image", COLOR_TEXT);
        if (have == FALSE)
        {
            ui_text (16, 9, "(no readable disk on this channel)", COLOR_GREY);
        }
        else if (info[0] == HL_FAILED)
        {
            ui_text (16, 9, "the host did not answer", COLOR_WARN);
        }
        else if (info[0] == HL_BLANK)
        {
            ui_text (16, 9, "blank: not formatted", COLOR_VALUE);
        }
        else if (info[0] == HL_FOREIGN)
        {
            ui_text (16, 9, "not a V32DOS disk", COLOR_VALUE);
        }
        else if (info[0] == HL_PLAIN)
        {
            ui_text (16, 9, "one V32DFS volume, no boot sector", COLOR_VALUE);
        }
        else if (info[0] == HL_DAMAGED)
        {
            ui_text (16, 9, "partition table damaged", COLOR_WARN);
        }
        else
        {
            text_init (&line, buffer);
            text_str (&line, "partitioned (layout v4)");
            ui_text (16, 9, text_text (&line), COLOR_VALUE);

            text_init (&line, buffer);
            text_dec (&line, info[4]);
            text_str (&line, " V32DFS volume(s):");
            for (k = 0; (k < info[4]) && (k < 4); k = k + 1)
            {
                text_add (&line, ' ');
                text_dec (&line, info[6 + k]);
            }
            if (info[4] > 0)
            {
                text_str (&line, " words");
            }
            ui_text (16, 10, text_text (&line), COLOR_VALUE);

            text_init (&line, buffer);
            if (info[2] > 0)
            {
                text_dec (&line, info[2]);
                text_str (&line, " words (format ");
                text_dec (&line, info[3]);
                if (info[10] > 0)
                {
                    text_str (&line, "), in #");
                    text_dec (&line, info[10]);
                }
                else
                {
                    text_str (&line, "), bootable");
                }
                ui_text (16, 11, text_text (&line), COLOR_OK);
            }
            else
            {
                if (info[11] > 0)
                {
                    text_str (&line, "none, area holds ");
                    text_dec (&line, info[11]);
                }
                else
                {
                    text_str (&line, "none (SYS installs one)");
                }
                ui_text (16, 11, text_text (&line), COLOR_GREY);
            }
        }

        end_frame ();
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the input device test: what the keyboard and the four gamepads are sending
//
static int *key_label (int code)
{
    switch (code)
    {
        case KEY_UP:        return "Up";
        case KEY_DOWN:      return "Down";
        case KEY_LEFT:      return "Left";
        case KEY_RIGHT:     return "Right";
        case KEY_CAPSLOCK:  return "CapsLock";
        case KEY_LSHIFT:    return "LShift";
        case KEY_RSHIFT:    return "RShift";
        case KEY_BACKSPACE: return "Backspace";
        case KEY_TAB:       return "Tab";
        case KEY_LCTRL:     return "LCtrl";
        case KEY_RCTRL:     return "RCtrl";
        case KEY_LALT:      return "LAlt";
        case KEY_RALT:      return "RAlt";
        case KEY_ENTER:     return "Enter";
        case KEY_ESCAPE:    return "Esc";
        case KEY_DELETE:    return "Del";
        case KEY_LGUI:      return "LGui";
        case KEY_RGUI:      return "RGui";
        case 32:            return "Space";
        case KEY_F1:        return "F1";
        case KEY_F2:        return "F2";
        case KEY_F3:        return "F3";
        case KEY_F4:        return "F4";
        case KEY_F5:        return "F5";
        case KEY_F6:        return "F6";
        case KEY_F7:        return "F7";
        case KEY_F8:        return "F8";
        case KEY_F9:        return "F9";
        case KEY_F10:       return "F10";
        case KEY_F11:       return "F11";
        case KEY_F12:       return "F12";
    }
    return "";
}

static int *control_label (int bit)
{
    switch (bit)
    {
        case 0:  return "Lf";
        case 1:  return "Rt";
        case 2:  return "Up";
        case 3:  return "Dn";
        case 4:  return "St";
        case 5:  return "A";
        case 6:  return "B";
        case 7:  return "X";
        case 8:  return "Y";
        case 9:  return "L";
        case 10: return "R";
    }
    return "";
}

static void setup_input_test (Bios *b)
{
    int   buffer[80];
    Text  line;
    int   key      = 0;
    int   escapes  = 0;
    int   port     = 0;
    int   bit      = 0;
    int   raw      = 0;
    int   code     = 0;
    int   name_ok  = 0;

    input_flush (&b->input);
    while (TRUE)
    {
        bios_new_frame (b);

        key        = input_get (&b->input);
        while (key != KEY_NONE)
        {
            if ((key == KEY_ESCAPE) || (key == KEY_PAD_B) || (key == KEY_PAD_X))
            {
                escapes = escapes + 1;
                if (escapes >= 2)
                {
                    return;
                }
            }
            else
            {
                escapes = 0;
            }
            key    = input_get (&b->input);
        }

        setup_screen (page_title (PAGE_INPUT_TEST), "Press keys and buttons: they are shown here",
                      "ESC twice to leave");

        // the keyboard
        ui_text (4, 3, "v32io Keyboard", COLOR_TEXT);
        if (settings_get (&b->settings, S_KBD) == 0)
        {
            ui_text (24, 3, "disabled in SETUP", COLOR_GREY);
        }
        else if (b->input.kbd_present == FALSE)
        {
            ui_text (24, 3, "not found on this port", COLOR_WARN);
        }
        else
        {
            text_init (&line, buffer);
            text_str (&line, "port ");
            text_dec (&line, settings_get (&b->settings, S_KBDPORT) + 1);
            ui_text (24, 3, text_text (&line), COLOR_OK);
        }

        ui_text (4, 4, "Latest event", COLOR_TEXT);
        if (b->input.events > 0)
        {
            code   = b->input.last_code;
            text_init (&line, buffer);
            name_ok = key_label (code)[0];
            if (name_ok != 0)
            {
                text_str (&line, key_label (code));
            }
            else if ((code > 32) && (code < 127))
            {
                text_add (&line, '\'');
                text_add (&line, code);
                text_add (&line, '\'');
            }
            text_str (&line, " (code ");
            text_dec (&line, code);
            text_str (&line, b->input.last_pressed ? ") pressed" : ") released");
            ui_text (24, 4, text_text (&line), COLOR_VALUE);
        }
        else
        {
            ui_text (24, 4, "none yet", COLOR_GREY);
        }
        text_init (&line, buffer);
        text_dec (&line, b->input.events);
        ui_text (4, 5, "Events seen", COLOR_TEXT);
        ui_text (24, 5, text_text (&line), COLOR_VALUE);

        // the gamepads
        for (port = 0; port < 4; port = port + 1)
        {
            select_gamepad (port);
            ui_text (4, 7 + port, "Gamepad", COLOR_TEXT);
            text_init (&line, buffer);
            text_dec (&line, port + 1);
            ui_text (12, 7 + port, text_text (&line), COLOR_TEXT);

            if (gamepad_is_connected () == 0)
            {
                ui_text (16, 7 + port, "--", COLOR_GREY);
            }
            else
            {
                raw    = read_controls ();
                for (bit = 0; bit < 9; bit = bit + 1)
                {
                    if ((raw >> bit) & 1)
                    {
                        ui_bar (16 + (bit * 5), 7 + port, 4, control_label (bit), COLOR_TEXT, COLOR_BAR);
                    }
                    else
                    {
                        ui_text (16 + (bit * 5), 7 + port, control_label (bit), COLOR_GREY);
                    }
                }
            }
        }
        select_gamepad (0);

        end_frame ();
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the main menu, and SETUP
//
static void menu_position (int item, int *col, int *row)
{
    if (item < MENU_LEFT_ITEMS)
    {
        *col       = 5;
        *row       = 3 + (item * 2);
    }
    else
    {
        *col       = 33;
        // monitor, host disks, input test | the two defaults | save, discard
        *row       = 3 + (item - MENU_LEFT_ITEMS);
        if (item >= MENU_FAILSAFE)
        {
            *row   = *row + 1;
        }
        if (item >= MENU_SAVE_EXIT)
        {
            *row   = *row + 1;
        }
    }
}

int bios_setup (Bios *self)
{
    Settings  original;
    int   cursor   = 0;
    int   key      = 0;
    int   item     = 0;
    int   col      = 0;
    int   row      = 0;
    int   result   = SETUP_STAY;
    int   changed  = FALSE;

    settings_copy_from (&original, &self->settings);
    input_flush (&self->input);

    while (TRUE)
    {
        bios_new_frame (self);

        result     = SETUP_STAY;
        key        = menu_key (input_get (&self->input));
        while (key != KEY_NONE)
        {
            if (key == KEY_DOWN)
            {
                if ((cursor != (MENU_LEFT_ITEMS - 1)) && (cursor != (MENU_ITEMS - 1)))
                {
                    cursor = cursor + 1;
                }
            }
            else if (key == KEY_UP)
            {
                if ((cursor != 0) && (cursor != MENU_LEFT_ITEMS))
                {
                    cursor = cursor - 1;
                }
            }
            else if ((key == KEY_LEFT) && (cursor >= MENU_LEFT_ITEMS))
            {
                cursor = cursor - MENU_LEFT_ITEMS;
            }
            else if ((key == KEY_RIGHT) && (cursor < MENU_LEFT_ITEMS))
            {
                cursor = cursor + MENU_LEFT_ITEMS;
                if (cursor >= MENU_ITEMS)
                {
                    cursor = MENU_ITEMS - 1;
                }
            }
            else if (key == KEY_ENTER)
            {
                if (cursor <= PAGE_PERIPHERALS)
                {
                    result = setup_settings_page (self, cursor);
                }
                else if (cursor == 5)
                {
                    setup_monitor (self);
                }
                else if (cursor == 6)
                {
                    setup_hostdev (self);
                }
                else if (cursor == 7)
                {
                    setup_input_test (self);
                }
                else if (cursor == MENU_FAILSAFE)
                {
                    if (setup_confirm (self, "Load Failsafe Defaults?"))
                    {
                        setup_load_defaults (self, DEFAULTS_FAILSAFE);
                    }
                }
                else if (cursor == MENU_OPTIMIZED)
                {
                    if (setup_confirm (self, "Load Optimized Defaults?"))
                    {
                        setup_load_defaults (self, DEFAULTS_OPTIMIZED);
                    }
                }
                else if (cursor == MENU_SAVE_EXIT)
                {
                    if (setup_confirm (self, save_question (self)))
                    {
                        result = SETUP_SAVE;
                    }
                }
                else
                {
                    if (setup_confirm (self, "Quit without saving?"))
                    {
                        result = SETUP_DISCARD;
                    }
                }
            }
            else if (key == KEY_F10)
            {
                if (setup_confirm (self, save_question (self)))
                {
                    result = SETUP_SAVE;
                }
            }
            else if (key == KEY_ESCAPE)
            {
                changed = (settings_same_as (&self->settings, &original) == FALSE);
                if ((changed == FALSE) || setup_confirm (self, "Quit without saving?"))
                {
                    result = SETUP_DISCARD;
                }
            }
            else if (key == KEY_F6)
            {
                if (setup_confirm (self, "Load Failsafe Defaults?"))
                {
                    setup_load_defaults (self, DEFAULTS_FAILSAFE);
                }
            }
            else if (key == KEY_F7)
            {
                if (setup_confirm (self, "Load Optimized Defaults?"))
                {
                    setup_load_defaults (self, DEFAULTS_OPTIMIZED);
                }
            }

            if (result != SETUP_STAY)
            {
                break;
            }
            key    = menu_key (input_get (&self->input));
        }

        if (result == SETUP_SAVE)
        {
            setup_apply (self);
            hardware_detect_card (&self->hardware);
            sound_hdd_access (&self->sound);
            settings_save_card (&self->settings);      // onto the memory card, if it is a V32DOS partitioned one
            return 1;
        }
        if (result == SETUP_DISCARD)
        {
            settings_copy_from (&self->settings, &original);
            setup_apply (self);
            return 0;
        }

        ui_begin ();
        setup_screen ("CMOS Setup Utility - Copyright (C) 2026 V32BIOS project",
                      menu_help (cursor),
                      "Cursor keys Move  ENTER Select  F10 Save & Exit  ESC/BKSP Exit");

        for (item = 0; item < MENU_ITEMS; item = item + 1)
        {
            menu_position (item, &col, &row);
            if (item == cursor)
            {
                ui_cells (col - 1, row, 26, 1, COLOR_BAR);          // the bar starts a cell left of
                ui_text  (col, row, menu_name (item), COLOR_BAR_TEXT);   // the text, which stays put
            }
            else
            {
                ui_text (col, row, menu_name (item), COLOR_TEXT);
            }
        }
        end_frame ();
    }
    return 0;
}
