////////////////////////////////////////////////////////////////////////////////////////
//
// setup.cpp - the SETUP utility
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
#define  PAGE_INPUT_TEST         6

#define  MENU_ITEMS              11
#define  MENU_LEFT_ITEMS         5
#define  MENU_FAILSAFE           7
#define  MENU_OPTIMIZED          8
#define  MENU_SAVE_EXIT          9
#define  MENU_DISCARD_EXIT       10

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
        case 6:  return "Input Device Test";
        case 7:  return "Load Failsafe Defaults";
        case 8:  return "Load Optimized Defaults";
        case 9:  return "Save & Exit Setup";
        case 10: return "Exit Without Saving";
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
        case 6:  return "See what the keyboard and gamepads are sending";
        case 7:  return "Load the safest settings: full test, no sounds";
        case 8:  return "Load the settings this BIOS recommends";
        case 9:  return "Keep the changes and restart";
        case 10: return "Throw the changes away and restart";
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
        case PAGE_BOOT:        return 3;
        case PAGE_SOUND:       return 4;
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
            return S_BOOT1 + index;
        case PAGE_SOUND:
            if (index == 0) { return S_VOLUME; }
            if (index == 1) { return S_BEEP; }
            if (index == 2) { return S_TICK; }
            return S_CHIME;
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
    b->hardware.detect_card ();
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

    b->input.flush ();
    while (TRUE)
    {
        b->new_frame ();

        key        = menu_key (b->input.get ());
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
            key    = menu_key (b->input.get ());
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
    b->input.configure (&b->settings);
    b->sound.apply     (&b->settings);
}

static void setup_load_defaults (Bios *b, int which)
{
    b->settings.load_defaults (which);
    setup_apply (b);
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

    b->input.flush ();
    while (TRUE)
    {
        b->new_frame ();
        b->clock.read ();
        id         = page_setting (page, cursor);

        key        = menu_key (b->input.get ());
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
                    b->settings.set (id, choice);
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
                b->settings.change (id, -1);
                setup_apply (b);
            }
            else if ((key == KEY_RIGHT) || (key == KEY_PLUS))
            {
                b->settings.change (id, 1);
                setup_apply (b);
            }
            else if (key == KEY_ENTER)
            {
                popup   = TRUE;
                choices = setting_choices (id);
                choice  = b->settings.get (id);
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
            key    = menu_key (b->input.get ());
        }

        setup_screen (page_title (page), setting_help (id),
                      "UP/DOWN Move  +/- Change  ENTER List  ESC/BKSP Back  F10 Save");

        row        = 4;

        // the standard page begins with the clock
        if (page == PAGE_STANDARD)
        {
            line.init (buffer);
            clock_date_text (&b->clock, b->settings.get (S_DATEFMT), &line);
            ui_text (4, 4, "Date", COLOR_TEXT);
            ui_text (24, 4, weekday_name (b->clock.weekday), COLOR_DIM);
            ui_text (30, 4, line.text (), COLOR_VALUE);
            line.init (buffer);
            clock_time_text (&b->clock, b->settings.get (S_TIMEFMT), &line);
            ui_text (4, 5, "Time", COLOR_TEXT);
            ui_text (30, 5, line.text (), COLOR_VALUE);
            row    = 7;
        }

        for (index = 0; index < count; index = index + 1)
        {
            id     = page_setting (page, index);
            line.init (buffer);
            line.str  (setting_choice_text (id, b->settings.get (id)));

            if (index == cursor)
            {
                ui_cells (3, row + index, 58, 1, COLOR_BAR);
            }
            ui_text (4, row + index, setting_name (id), COLOR_TEXT);
            ui_text (40, row + index, line.text (), COLOR_VALUE);
        }

        if (page == PAGE_STANDARD)
        {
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
    ui_text (30, row, value->text (), color);
}

static void setup_monitor (Bios *b)
{
    int   buffer[80];
    Text  line;
    int   key      = 0;
    int   port     = 0;
    int   secs     = 0;

    b->input.flush ();
    while (TRUE)
    {
        b->new_frame ();
        b->clock.read ();
        b->hardware.detect ();

        key        = menu_key (b->input.get ());
        while (key != KEY_NONE)
        {
            if (key == KEY_ESCAPE)
            {
                return;
            }
            key    = menu_key (b->input.get ());
        }

        setup_screen (page_title (PAGE_MONITOR), "Live status of the console", "ESC/BKSP Back");

        line.init (buffer);
        line.dec  (CPU_MHZ);
        line.str  (" MHz   (250000 cycles per frame)");
        monitor_row (3, "Main Processor", &line, COLOR_VALUE);

        line.init (buffer);
        line.dec  (get_cycle_counter ());
        line.str  (" cycles used so far this frame");
        monitor_row (4, "Frame Load", &line, COLOR_VALUE);

        secs       = get_frame_counter () / 60;
        line.init (buffer);
        line.dec  (secs / 60);
        line.add  (':');
        line.dec2 (secs % 60);
        line.str  ("   (frame ");
        line.dec  (get_frame_counter ());
        line.add  (')');
        monitor_row (5, "Uptime", &line, COLOR_VALUE);

        line.init (buffer);
        line.str  ("4096 kW  0x00000000 - 0x003FFFFF");
        monitor_row (6, "RAM", &line, COLOR_VALUE);

        line.init (buffer);
        line.str  (BIOS_NAME);
        line.add  (' ');
        line.str  (BIOS_VERSION);
        line.str  ("  (ROM at 0x10000000)");
        monitor_row (7, "BIOS", &line, COLOR_VALUE);

        line.init (buffer);
        if (b->hardware.cart_present)
        {
            line.dec (b->hardware.cart_words);
            line.str (" words, ");
            line.dec (b->hardware.cart_textures);
            line.str (" textures, ");
            line.dec (b->hardware.cart_sounds);
            line.str (" sounds");
        }
        else
        {
            line.str ("not present");
        }
        monitor_row (8, "Cartridge", &line, COLOR_VALUE);

        line.init (buffer);
        if (b->hardware.card_present)
        {
            line.dec (MEMCARD_KWORDS);
            line.str ("kW  ");
            if (b->hardware.card_blank)
            {
                line.str ("[blank]");
            }
            else
            {
                line.add ('[');
                line.str (b->hardware.card_label);
                line.add (']');
            }
        }
        else
        {
            line.str ("not present");
        }
        monitor_row (9, "Memory Card", &line, COLOR_VALUE);

        line.init (buffer);
        for (port = 0; port < 4; port = port + 1)
        {
            line.dec (port + 1);
            line.add (':');
            if (b->hardware.pad_present[port])
            {
                line.str ("yes  ");
            }
            else
            {
                line.str ("--   ");
            }
        }
        monitor_row (10, "Gamepads", &line, COLOR_VALUE);

        line.init (buffer);
        clock_date_text (&b->clock, b->settings.get (S_DATEFMT), &line);
        line.str  ("  ");
        clock_time_text (&b->clock, b->settings.get (S_TIMEFMT), &line);
        monitor_row (11, "Date / Time", &line, COLOR_VALUE);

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

    b->input.flush ();
    while (TRUE)
    {
        b->new_frame ();

        key        = b->input.get ();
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
            key    = b->input.get ();
        }

        setup_screen (page_title (PAGE_INPUT_TEST), "Press keys and buttons: they are shown here",
                      "ESC twice to leave");

        // the keyboard
        ui_text (4, 3, "v32io Keyboard", COLOR_TEXT);
        if (b->settings.get (S_KBD) == 0)
        {
            ui_text (24, 3, "disabled in SETUP", COLOR_GREY);
        }
        else if (b->input.kbd_present == FALSE)
        {
            ui_text (24, 3, "not found on this port", COLOR_WARN);
        }
        else
        {
            line.init (buffer);
            line.str  ("port ");
            line.dec  (b->settings.get (S_KBDPORT) + 1);
            ui_text (24, 3, line.text (), COLOR_OK);
        }

        ui_text (4, 4, "Latest event", COLOR_TEXT);
        if (b->input.events > 0)
        {
            code   = b->input.last_code;
            line.init (buffer);
            name_ok = key_label (code)[0];
            if (name_ok != 0)
            {
                line.str (key_label (code));
            }
            else if ((code > 32) && (code < 127))
            {
                line.add ('\'');
                line.add (code);
                line.add ('\'');
            }
            line.str (" (code ");
            line.dec (code);
            line.str (b->input.last_pressed ? ") pressed" : ") released");
            ui_text (24, 4, line.text (), COLOR_VALUE);
        }
        else
        {
            ui_text (24, 4, "none yet", COLOR_GREY);
        }
        line.init (buffer);
        line.dec  (b->input.events);
        ui_text (4, 5, "Events seen", COLOR_TEXT);
        ui_text (24, 5, line.text (), COLOR_VALUE);

        // the gamepads
        for (port = 0; port < 4; port = port + 1)
        {
            select_gamepad (port);
            ui_text (4, 7 + port, "Gamepad", COLOR_TEXT);
            line.init (buffer);
            line.dec  (port + 1);
            ui_text (12, 7 + port, line.text (), COLOR_TEXT);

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
        *row       = 4 + (item - MENU_LEFT_ITEMS) + ((item - MENU_LEFT_ITEMS) / 2);
    }
}

int Bios::setup (void)
{
    Settings  original;
    int   cursor   = 0;
    int   key      = 0;
    int   item     = 0;
    int   col      = 0;
    int   row      = 0;
    int   result   = SETUP_STAY;
    int   changed  = FALSE;

    original.copy_from (&settings);
    input.flush ();

    while (TRUE)
    {
        new_frame ();

        result     = SETUP_STAY;
        key        = menu_key (input.get ());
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
                    result = setup_settings_page (this, cursor);
                }
                else if (cursor == 5)
                {
                    setup_monitor (this);
                }
                else if (cursor == 6)
                {
                    setup_input_test (this);
                }
                else if (cursor == MENU_FAILSAFE)
                {
                    if (setup_confirm (this, "Load Failsafe Defaults?"))
                    {
                        setup_load_defaults (this, DEFAULTS_FAILSAFE);
                    }
                }
                else if (cursor == MENU_OPTIMIZED)
                {
                    if (setup_confirm (this, "Load Optimized Defaults?"))
                    {
                        setup_load_defaults (this, DEFAULTS_OPTIMIZED);
                    }
                }
                else if (cursor == MENU_SAVE_EXIT)
                {
                    if (setup_confirm (this, save_question (this)))
                    {
                        result = SETUP_SAVE;
                    }
                }
                else
                {
                    if (setup_confirm (this, "Quit without saving?"))
                    {
                        result = SETUP_DISCARD;
                    }
                }
            }
            else if (key == KEY_F10)
            {
                if (setup_confirm (this, save_question (this)))
                {
                    result = SETUP_SAVE;
                }
            }
            else if (key == KEY_ESCAPE)
            {
                changed = (settings.same_as (&original) == FALSE);
                if ((changed == FALSE) || setup_confirm (this, "Quit without saving?"))
                {
                    result = SETUP_DISCARD;
                }
            }
            else if (key == KEY_F6)
            {
                if (setup_confirm (this, "Load Failsafe Defaults?"))
                {
                    setup_load_defaults (this, DEFAULTS_FAILSAFE);
                }
            }
            else if (key == KEY_F7)
            {
                if (setup_confirm (this, "Load Optimized Defaults?"))
                {
                    setup_load_defaults (this, DEFAULTS_OPTIMIZED);
                }
            }

            if (result != SETUP_STAY)
            {
                break;
            }
            key    = menu_key (input.get ());
        }

        if (result == SETUP_SAVE)
        {
            setup_apply (this);
            hardware.detect_card ();
            settings.save_card ();      // onto the memory card, if it is a V32DOS partitioned one
            return 1;
        }
        if (result == SETUP_DISCARD)
        {
            settings.copy_from (&original);
            setup_apply (this);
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
