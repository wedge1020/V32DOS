////////////////////////////////////////////////////////////////////////////////////////
//
// boot.cpp - the boot menu, the boot devices, and the hand-over to the program
//
// Boot devices: CART: (the cartridge: its program starts at 0x20000000) and MEM: (the
// memory card). MEM: is a stub for now: a card that is there has no boot sector yet
// (see docs/BOOT.md for the layout this BIOS proposes), so it reports BOOT_NO_SECTOR and
// the next device in the order is tried.
//
////////////////////////////////////////////////////////////////////////////////////////

static int *device_name (int device)
{
    switch (device)
    {
        case DEV_CART:  return "CART:";
        case DEV_MEM:   return "MEM:";
    }
    return "none";
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_handoff(): leave the machine as the cartridge expects to find it, and start it.
// Never returns.
//
void Bios::boot_handoff (void)
{
    sound.stop_all ();
    sound.reset    ();

    // drawing state as at power-on, and one black frame
    select_texture     (-1);
    set_blending_mode  (blending_alpha);
    set_multiply_color (color_white);
    set_drawing_scale  (1.0, 1.0);
    set_drawing_angle  (0.0);
    select_gamepad     (0);
    clear_screen       (color_black);
    end_frame          ();

    // RAM as the memory test left it is zero, except where the BIOS itself has been
    // working: the bottom words, and the top 4 kW, which hold the stack this function is
    // running on. That is cleared by the last instructions, which need no stack (the
    // block instructions take CR = R11, SR = R12 and DR = R13): then the cartridge
    // starts with all of RAM zero.
    memset ((int *) ADDR_RAM_FIRST, 0, MEMTEST_LOW_RESERVED);

    asm
    {
        "MOV  R13, 0x003FF000"
        "MOV  R12, 0"
        "MOV  R11, 0x1000"
        "SETS"
        "MOV  R14, 0x003FFFFF"
        "MOV  R15, 0x003FFFFF"
        "JMP  0x20000000"
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_try(): try one device. Returns BOOT_ABSENT or BOOT_NO_SECTOR; does not return
// when it boots.
//
int Bios::boot_try (int device)
{
    hardware.detect ();

    if (device == DEV_CART)
    {
        if (hardware.cart_present == FALSE)
        {
            return BOOT_ABSENT;
        }
        boot_handoff ();
    }

    if (device == DEV_MEM)
    {
        if (hardware.card_present == FALSE)
        {
            return BOOT_ABSENT;
        }
        // the boot sector is not defined yet: see docs/BOOT.md
        return BOOT_NO_SECTOR;
    }

    return BOOT_ABSENT;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_failure(): "no bootable device". Waits, and tries again when a cartridge shows
// up. Returns 1 when the user asks for SETUP, 0 for the boot menu.
//
int Bios::boot_failure (void)
{
    int   buffer[80];
    Text  line;
    int   key      = 0;
    int   frames   = 0;
    int   device   = 0;
    int   bob      = 0;

    while (TRUE)
    {
        new_frame ();
        frames     = frames + 1;

        key        = input.get ();
        while (key != KEY_NONE)
        {
            if (is_setup_key (key))
            {
                return 1;
            }
            if (is_menu_key (key))
            {
                return 0;
            }
            key    = input.get ();
        }

        // a cartridge put in now boots
        if ((frames % 20) == 0)
        {
            hardware.detect ();
            if (hardware.cart_present)
            {
                boot_try (DEV_CART);
            }
        }

        ui_clear (COLOR_ERROR_BG);
        ui_logo  (6, 4, 1.0);
        ui_text  (12, 1, "V32BIOS - No bootable device", COLOR_POST_BRIGHT);

        // a cartridge being offered to the console
        bob        = (frames / 20) % 2;
        set_multiply_color (color_white);
        select_region      (region_cartridge);
        draw_region_at     (20 + 58, 90 + (bob * 6));
        select_region      (region_console);
        draw_region_at     (20, 160);

        ui_text (26, 5, "No bootable device was found.", COLOR_POST_BRIGHT);
        for (device = 0; device < NUM_DEVICES; device = device + 1)
        {
            if (device != DEV_NONE)
            {
                line.init (buffer);
                line.str  (device_name (device));
                line.pad  (8);
                switch (b_result[device])
                {
                    case BOOT_ABSENT:    line.str ("nothing inserted");      break;
                    case BOOT_NO_SECTOR: line.str ("no boot sector");        break;
                    default:             line.str ("not tried (disabled)");  break;
                }
                ui_text (26, 7 + device, line.text (), COLOR_POST_TEXT);
            }
        }
        ui_text (26, 11, "Insert a cartridge to start it.", COLOR_POST_TEXT);
        ui_text (26, 15, "DEL / CTRL+S   SETUP", COLOR_POST_HINT);
        ui_text (26, 16, "F8 / CTRL+B    Boot Menu", COLOR_POST_HINT);

        end_frame ();
    }

    return 0;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot(): `device` first (unless DEV_NONE), then the devices in the order SETUP has set
//
int Bios::boot (int device)
{
    int   order    = 0;
    int   next     = 0;
    int   result   = 0;

    while (TRUE)
    {
        for (next = 0; next < NUM_DEVICES; next = next + 1)
        {
            b_result[next] = BOOT_NOT_TRIED;
        }

        if (device != DEV_NONE)
        {
            b_result[device] = boot_try (device);
        }
        for (order = 0; order < 3; order = order + 1)
        {
            next       = settings.get (S_BOOT1 + order);
            if ((next != DEV_NONE) && (next != device))
            {
                b_result[next] = boot_try (next);
            }
        }

        // nothing started
        result         = boot_failure ();
        if (result    == 0)
        {
            // the boot menu was asked for: leave it to the caller
            return 0;
        }
        return 1;
    }
    return 0;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_menu(): F8's list of devices. Returns the device chosen, DEV_NONE for "the usual
// order" (ESC), or -1 for SETUP.
//
int Bios::boot_menu (void)
{
    int   buffer[80];
    Text  line;
    int   key      = 0;
    int   cursor   = 0;
    int   count    = 3;
    int   item     = 0;
    int   color    = 0;
    int   device   = 0;

    hardware.detect ();
    input.flush ();

    while (TRUE)
    {
        new_frame ();

        key        = menu_key (input.get ());
        while (key != KEY_NONE)
        {
            if (key == KEY_UP)
            {
                cursor = (cursor + count - 1) % count;
            }
            else if (key == KEY_DOWN)
            {
                cursor = (cursor + 1) % count;
            }
            else if (key == KEY_ENTER)
            {
                if (cursor == 0)
                {
                    return DEV_CART;
                }
                if (cursor == 1)
                {
                    return DEV_MEM;
                }
                return -1;
            }
            else if (key == KEY_ESCAPE)
            {
                return DEV_NONE;
            }
            key    = menu_key (input.get ());
        }

        ui_clear (COLOR_POST_BG);
        ui_logo  (6, 4, 1.0);
        ui_text  (12, 0, BIOS_NAME, COLOR_POST_BRIGHT);
        ui_text  (12, 1, "Boot Menu", COLOR_POST_TEXT);

        ui_frame (16, 5, 32, 9, COLOR_FRAME);
        ui_center (6, "Please select boot device:", COLOR_TITLE);

        for (item = 0; item < count; item = item + 1)
        {
            line.init (buffer);
            if (item == 0)
            {
                line.str ("CART:  Cartridge");
                if (hardware.cart_present == FALSE)
                {
                    line.str (" (empty)");
                }
            }
            else if (item == 1)
            {
                line.str ("MEM:   Memory Card");
                if (hardware.card_present == FALSE)
                {
                    line.str (" (empty)");
                }
            }
            else
            {
                line.str ("Enter SETUP");
            }

            color      = COLOR_POST_BRIGHT;
            if (((item == 0) && (hardware.cart_present == FALSE)) ||
                ((item == 1) && (hardware.card_present == FALSE)))
            {
                color  = COLOR_GREY;
            }

            if (item == cursor)
            {
                ui_bar (18, 8 + item, 28, line.text (), COLOR_BAR_TEXT, COLOR_BAR);
            }
            else
            {
                ui_text (18, 8 + item, line.text (), color);
            }
        }

        ui_text (16, 15, "UP/DOWN select   ENTER boot   ESC cancel", COLOR_POST_HINT);
        end_frame ();
    }

    return DEV_NONE;
}
