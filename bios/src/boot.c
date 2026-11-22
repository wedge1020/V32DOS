////////////////////////////////////////////////////////////////////////////////////////
//
// boot.c - the boot menu, the boot devices, and the hand-over to the program
//
// Boot devices: CART: (the cartridge: its program starts at 0x20000000) and MEM: (the
// memory card). MEM: boots the boot image of a partitioned V32DOS card (layout v4, see
// docs/BOOT.md); a card without a boot sector or without an image reports BOOT_NO_SECTOR
// or BOOT_NO_IMAGE, and the next device in the order is tried.
//
////////////////////////////////////////////////////////////////////////////////////////

static int *device_name (int device)
{
    switch (device)
    {
        case DEV_CART:  return "CART:";
        case DEV_MEM:   return "MEM:";
        case DEV_ROM:   return "BIOS:";
        case DEV_HOST:  return "DISK:";
    }
    return "none";
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_handoff(): leave the machine as the cartridge expects to find it, and start it.
// Never returns.
//
void bios_boot_handoff (Bios *self, int entry, int hint)
{
    int   volume   = romvol_address () | hint;     // hint: BOOT_HINT_DISK, or 0 (docs/BOOT.md)
    int   bootdev  = self->b_device;               // BOOTINFO word 1

    if (settings_get (&self->settings, S_HDD) == 0)
    {
        volume     = volume | BOOT_HINT_NOHDD;
    }

    sound_stop_all (&self->sound);
    sound_reset (&self->sound);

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
    // starts with all of RAM zero -- but for the last word, where the address of the ROM
    // volume is left for whoever wants it (romvol.c).
    memset ((int *) ADDR_RAM_FIRST, 0, MEMTEST_LOW_RESERVED);
    if (self->host.dirty)
    {
        memset ((int *) HD_SCRATCH, 0, HD_SCRATCH_WORDS);       // the host disk's boot sector was read here
    }

    // BOOTINFO words 0 and 1 (0x003FFFC0, C1) are written last, after the clearing. Word 0: 0x4E495807 = "NIX", bit 0: this
    // BIOS honours the fault vector, bit 1: it needs the key (error.c), bit 2: word 1 says the boot device. Word 1: the DEV_*
    // booted (1 CART, 2 MEM, 3 BIOS, 4 DISK; docs/BOOT.md). They are the only RAM words besides the last that the cartridge
    // does not find zero.
    asm
    {
        "MOV  R10, {entry}"
        "MOV  R9,  {volume}"
        "MOV  R7,  {bootdev}"
        "MOV  R13, 0x003FF000"
        "MOV  R12, 0"
        "MOV  R11, 0x1000"
        "SETS"
        "MOV  [0x003FFFFF], R9"
        "MOV  R8,  0x4E495807"
        "MOV  [0x003FFFC0], R8"
        "MOV  [0x003FFFC1], R7"
        "MOV  R14, 0x003FFFFF"
        "MOV  R15, 0x003FFFFF"
        "JMP  R10"
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_card(): the boot image of a partitioned memory card (docs/BOOT.md). The checks come
// first and nothing is copied until they pass; the image is read from the card where it
// is, so the RAM the cartridge will see stays untouched (zero) apart from the image.
//
//   boot sector (card word 88):  0 "V32B"  1 version  2 load address  3 payload words
//     4 entry  5 checksum (the sum of the payload words)  8-135 the partition table
//   payload (from word 88 + 136):
//     version 1  the program, loaded at the sector's address, started at its entry address
//     version 2  a relocatable module body: nimage, ndata, ncode, ndatar, the image, the
//                ncode code relocation indices, the ndatar data relocation indices.
//                The image goes to BOOT_LOAD_ADDRESS, the globals right behind it; every
//                code address in it was built for 0x20000000 and moves by the difference,
//                every data address by where the globals are. It starts at its first word.
//
int bios_boot_card (Bios *self)
{
    int  *card      = (int *) ADDR_MEMCARD;
    int  *sector    = card + CARD_BOOT_AT;
    int  *area      = (int *) 0;

    hardware_detect_card (&self->hardware);
    sound_hdd_access (&self->sound);
    if (self->hardware.card_parted == FALSE)
    {
        if ((card[20] == CARD_MAGIC) && (romvol_kernel () != 0))
        {
            bios_boot_handoff (self, romvol_kernel (), 0);        // a card of V32DOS volumes, nothing to boot: the kernel
        }
        return BOOT_NO_SECTOR;
    }
    if (sector[3]  >  0)
    {
        return bios_boot_image (self, sector, sector + CARD_BOOT_HEADER,
                                self->hardware.card_boot_words - CARD_BOOT_HEADER, BOOT_LOAD_LIMIT);
    }
    // no image in the boot sector: the first boot image area of the table, if it holds one
    area            = bios_boot_area (sector, CARD_USABLE_WORDS);
    if (area       == (int *) 0)
    {
        if ((bios_has_volume (sector) == TRUE) && (romvol_kernel () != 0))
        {
            bios_boot_handoff (self, romvol_kernel (), 0);        // volumes but no image: the kernel boots from MEM:
        }
        return BOOT_NO_IMAGE;
    }
    return bios_boot_image (self, card + area[1], card + area[1] + CARD_IMG_HEADER, area[2] - CARD_IMG_HEADER,
                            BOOT_LOAD_LIMIT);
}

// Does the partition table of the boot sector `sector` hold a V32DOS volume (type 1)? A medium with one but no
// boot image is started through the BIOS's own V32DOS kernel (bios_boot_kernel).
int bios_has_volume (int *sector)
{
    int   index     = 0;

    for (index = 0; index < CARD_PARTS; index = index + 1)
    {
        if (sector[CARD_PART_AT + (index * CARD_PART_WORDS)] == CARD_PART_DFS)
        {
            return TRUE;
        }
    }
    return FALSE;
}

// The first boot image area in the partition table of the boot sector `sector` (type 3 that lies above
// CARD_PART_FIRST and inside `total` words): its table entry, or 0.
int *bios_boot_area (int *sector, int total)
{
    int   index     = 0;
    int  *entry     = (int *) 0;

    for (index = 0; index < CARD_PARTS; index = index + 1)
    {
        entry       = sector + CARD_PART_AT + (index * CARD_PART_WORDS);
        if ((entry[0] == CARD_PART_BOOT) && (entry[1] >= CARD_PART_FIRST) && (entry[2] > CARD_IMG_HEADER) &&
            ((entry[1] + entry[2]) <= total))
        {
            return entry;
        }
    }
    return (int *) 0;
}

// The image: its 8-word header at `sector` (the boot sector's first words, or the first of a boot image area),
// its payload at `payload`, `avail` words of payload fit there. `limit` is the first RAM address the image may
// not reach (the BIOS's stack, or the scratch RAM of a host disk).
int bios_boot_image (Bios *self, int *sector, int *payload, int avail, int limit)
{
    int  *code      = (int *) 0;
    int  *list      = (int *) 0;
    int   words     = 0;
    int   index     = 0;
    int   sum       = 0;
    int   nimage    = 0;
    int   ndata     = 0;
    int   ncode     = 0;
    int   ndatar    = 0;
    int   load      = 0;
    int   data      = 0;
    int   entry     = 0;

    words           = sector[3];
    if ((sector[0] != CARD_BOOT_MAGIC) || (words <= 0))
    {
        return BOOT_NO_IMAGE;
    }
    if (words      >  avail)
    {
        return BOOT_BAD_IMAGE;
    }
    for (index = 0; index < words; index = index + 1)
    {
        sum         = sum + payload[index];
    }
    if (sum        != sector[5])
    {
        return BOOT_BAD_IMAGE;
    }

    if (sector[1]  == 1)
    {
        // version 1: a program for a fixed address
        load        = sector[2];
        entry       = sector[4];
        if ((load  <  BOOT_LOAD_ADDRESS) || ((load + words) > limit) ||
            (entry <  load) || (entry >= (load + words)))
        {
            return BOOT_BAD_IMAGE;
        }
        memcpy ((int *) load, payload, words);
        bios_boot_handoff (self, entry, 0);
    }
    if (sector[1]  != 2)
    {
        return BOOT_BAD_IMAGE;
    }

    // version 2: the counts, then check that the lists and the globals fit
    nimage          = payload[0];
    ndata           = payload[1];
    ncode           = payload[2];
    ndatar          = payload[3];
    if ((nimage    <  5) || (ndata < 0) || (ncode < 0) || (ndatar < 0) ||
        ((4 + nimage + ncode + ndatar) != words) ||
        ((BOOT_LOAD_ADDRESS + nimage + ndata) > limit))
    {
        return BOOT_BAD_IMAGE;
    }
    list            = payload + 4 + nimage;
    for (index = 0; index < (ncode + ndatar); index = index + 1)
    {
        if ((list[index] < 0) || (list[index] >= nimage))
        {
            return BOOT_BAD_IMAGE;
        }
    }

    load            = BOOT_LOAD_ADDRESS;
    data            = load + nimage;
    code            = (int *) load;
    memcpy (code, payload + 4, nimage);
    for (index = 0; index < ndata; index = index + 1)
    {
        code[nimage + index] = 0;
    }
    for (index = 0; index < ncode; index = index + 1)
    {
        code[list[index]] = code[list[index]] + (load - ADDR_CART_START);
    }
    for (index = 0; index < ndatar; index = index + 1)
    {
        code[list[ncode + index]] = code[list[ncode + index]] + data;
    }
    bios_boot_handoff (self, load + sector[4], 0);
    return BOOT_BAD_IMAGE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_host(): the boot image of a v32dev host disk (hostdev.c). The disk is laid out as the
// memory card is (docs/BOOT.md: the card header in its words 20-23, the boot sector at word 88),
// so the same boot sector and image are used. Its first words are read into the scratch RAM,
// the checks are the card's, and the image is started from there (the scratch is cleared
// again in boot_handoff).
//
int bios_boot_host (Bios *self)
{
    HostDev *host   = &self->host;
    int  *buffer    = (int *) HD_SCRATCH;
    int  *area      = (int *) 0;
    int   c         = 0;
    int   words     = 0;
    int   total     = 0;

    host->message   = "Waiting for the host disk (v32dev) ...";
    if (hostdev_wait_disk (self, 40) == FALSE)
    {
        return BOOT_ABSENT;
    }
    c               = hostdev_disk (host);
    host->message   = "Reading the boot sector from the host disk ...";
    if ((c < 0) || (hostdev_read (self, c, 0, buffer, CARD_BOOT_AT + CARD_BOOT_HEADER) == FALSE))
    {
        return BOOT_ABSENT;
    }
    if ((buffer[20] != CARD_MAGIC) || (buffer[21] != CARD_VERSION_PART) || (buffer[22] != CARD_BOOT_AT) ||
        (buffer[23] < CARD_BOOT_HEADER) || (buffer[23] > CARD_BOOT_AREA) ||
        (buffer[CARD_BOOT_AT] != CARD_BOOT_MAGIC))
    {
        return BOOT_NO_SECTOR;
    }
    if (buffer[CARD_BOOT_AT + 3] > 0)
    {
        // the image is in the boot sector
        words       = buffer[23];
        host->message = "Reading the boot image from the host disk ...";
        if (hostdev_read (self, c, 0, buffer, CARD_BOOT_AT + words) == FALSE)
        {
            return BOOT_ABSENT;
        }
        return bios_boot_image (self, buffer + CARD_BOOT_AT, buffer + CARD_BOOT_AT + CARD_BOOT_HEADER,
                                words - CARD_BOOT_HEADER, HD_SCRATCH);
    }
    // a boot image area: the first words of it say how many to read
    total           = host->sectors[c] * host->sector_words[c];
    area            = bios_boot_area (buffer + CARD_BOOT_AT, total);
    if (area       == (int *) 0)
    {
        if ((bios_has_volume (buffer + CARD_BOOT_AT) == TRUE) && (romvol_kernel () != 0))
        {
            bios_boot_handoff (self, romvol_kernel (), BOOT_HINT_DISK);   // volumes but no image: the kernel boots from DISK:
        }
        return BOOT_NO_IMAGE;
    }
    host->message   = "Reading the boot image from the host disk ...";
    total           = area[1];
    words           = area[2];
    if (hostdev_read (self, c, total, buffer, CARD_IMG_HEADER) == FALSE)
    {
        return BOOT_ABSENT;
    }
    if ((buffer[0] != CARD_BOOT_MAGIC) || (buffer[3] <= 0))
    {
        return BOOT_NO_IMAGE;
    }
    if ((buffer[3] > (words - CARD_IMG_HEADER)) || ((buffer[3] + CARD_IMG_HEADER) > HD_DATA_WORDS))
    {
        return BOOT_BAD_IMAGE;
    }
    words           = buffer[3];
    if (hostdev_read (self, c, total, buffer, CARD_IMG_HEADER + words) == FALSE)
    {
        return BOOT_ABSENT;
    }
    return bios_boot_image (self, buffer, buffer + CARD_IMG_HEADER, words, HD_SCRATCH);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_try(): try one device. Returns BOOT_ABSENT or BOOT_NO_SECTOR; does not return
// when it boots.
//
int bios_boot_try (Bios *self, int device)
{
    hardware_detect (&self->hardware);
    self->b_device  = device;           // what BOOTINFO word 1 will say, whichever way this device boots

    if (device == DEV_CART)
    {
        if (self->hardware.cart_present == FALSE)
        {
            return BOOT_ABSENT;
        }
        bios_boot_handoff (self, ADDR_CART_START, 0);
    }

    if (device == DEV_ROM)
    {
        if (romvol_kernel () == 0)
        {
            return BOOT_ABSENT;
        }
        bios_boot_handoff (self, romvol_kernel (), 0);
    }

    if (device == DEV_MEM)
    {
        if (self->hardware.card_present == FALSE)
        {
            return BOOT_ABSENT;
        }
        return bios_boot_card (self);
    }

    if (device == DEV_HOST)
    {
        return bios_boot_host (self);
    }

    return BOOT_ABSENT;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// boot_failure(): "no bootable device". Waits, and tries again when a cartridge shows
// up. Returns 1 when the user asks for SETUP, 0 for the boot menu.
//
int bios_boot_failure (Bios *self)
{
    int   buffer[80];
    Text  line;
    int   key      = 0;
    int   frames   = 0;
    int   device   = 0;
    int   bob      = 0;

    while (TRUE)
    {
        bios_new_frame (self);
        frames     = frames + 1;

        key        = input_get (&self->input);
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
            key    = input_get (&self->input);
        }

        // a cartridge put in now boots
        if ((frames % 20) == 0)
        {
            hardware_detect (&self->hardware);
            if (self->hardware.cart_present)
            {
                bios_boot_try (self, DEV_CART);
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
                text_init (&line, buffer);
                text_str (&line, device_name (device));
                text_pad (&line, 8);
                switch (self->b_result[device])
                {
                    case BOOT_ABSENT:
                        if (device == DEV_ROM)
                        {
                            text_str (&line, "no V32DOS in this BIOS");
                        }
                        else if (device == DEV_HOST)
                        {
                            text_str (&line, "no host disk (v32dev)");
                        }
                        else
                        {
                            text_str (&line, "nothing inserted");
                        }
                        break;
                    case BOOT_NO_SECTOR: text_str (&line, "no boot sector");        break;
                    case BOOT_NO_IMAGE:  text_str (&line, "no boot image");         break;
                    case BOOT_BAD_IMAGE: text_str (&line, "boot image is damaged"); break;
                    default:             text_str (&line, "not tried (disabled)");  break;
                }
                ui_text (26, 7 + device, text_text (&line), COLOR_POST_TEXT);
            }
        }
        ui_text (26, 12, "Insert a cartridge to start it.", COLOR_POST_TEXT);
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
int bios_boot (Bios *self, int device)
{
    int   order    = 0;
    int   next     = 0;
    int   result   = 0;

    while (TRUE)
    {
        for (next = 0; next < NUM_DEVICES; next = next + 1)
        {
            self->b_result[next] = BOOT_NOT_TRIED;
        }

        if (device != DEV_NONE)
        {
            self->b_result[device] = bios_boot_try (self, device);
        }
        for (order = 0; order < BOOT_SLOTS; order = order + 1)
        {
            next       = settings_get (&self->settings, boot_setting (order));
            if ((next != DEV_NONE) && (next != device))
            {
                self->b_result[next] = bios_boot_try (self, next);
            }
        }

        // nothing started
        result         = bios_boot_failure (self);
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
int bios_boot_menu (Bios *self)
{
    int   buffer[80];
    Text  line;
    int   key      = 0;
    int   cursor   = 0;
    int   count    = 5;
    int   item     = 0;
    int   color    = 0;

    hardware_detect (&self->hardware);
    input_flush (&self->input);

    while (TRUE)
    {
        bios_new_frame (self);
        hostdev_probe (&self->host);

        key        = menu_key (input_get (&self->input));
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
                if (cursor == 2)
                {
                    return DEV_ROM;
                }
                if (cursor == 3)
                {
                    return DEV_HOST;
                }
                return -1;
            }
            else if (key == KEY_ESCAPE)
            {
                return DEV_NONE;
            }
            key    = menu_key (input_get (&self->input));
        }

        ui_clear (COLOR_POST_BG);
        ui_logo  (6, 4, 1.0);
        ui_text  (12, 0, BIOS_NAME, COLOR_POST_BRIGHT);
        ui_text  (12, 1, "Boot Menu", COLOR_POST_TEXT);

        ui_frame (16, 5, 32, 9, COLOR_FRAME);
        ui_center (6, "Please select boot device:", COLOR_TITLE);

        for (item = 0; item < count; item = item + 1)
        {
            text_init (&line, buffer);
            if (item == 0)
            {
                text_str (&line, "CART:  Cartridge");
                if (self->hardware.cart_present == FALSE)
                {
                    text_str (&line, " (empty)");
                }
            }
            else if (item == 1)
            {
                text_str (&line, "MEM:   Memory Card");
                if (self->hardware.card_present == FALSE)
                {
                    text_str (&line, " (empty)");
                }
            }
            else if (item == 2)
            {
                text_str (&line, "BIOS:  V32DOS (ROM)");
                if (romvol_kernel () == 0)
                {
                    text_str (&line, " (none)");
                }
            }
            else if (item == 3)
            {
                text_str (&line, "DISK:  Host Disk");
                if (hostdev_disk (&self->host) < 0)
                {
                    text_str (&line, " (none)");
                }
            }
            else
            {
                text_str (&line, "Enter SETUP");
            }

            color      = COLOR_POST_BRIGHT;
            if (((item == 0) && (self->hardware.cart_present == FALSE)) ||
                ((item == 1) && (self->hardware.card_present == FALSE)) ||
                ((item == 2) && (romvol_kernel () == 0)) ||
                ((item == 3) && (hostdev_disk (&self->host) < 0)))
            {
                color  = COLOR_GREY;
            }

            if (item == cursor)
            {
                ui_bar (18, 8 + item, 28, text_text (&line), COLOR_BAR_TEXT, COLOR_BAR);
            }
            else
            {
                ui_text (18, 8 + item, text_text (&line), color);
            }
        }

        ui_text (16, 15, "UP/DOWN select  ENTER boot  ESC/BKSP cancel", COLOR_POST_HINT);
        end_frame ();
    }

    return DEV_NONE;
}
