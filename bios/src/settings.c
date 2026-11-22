////////////////////////////////////////////////////////////////////////////////////////
//
// settings.c - the settings' names, choices, help texts and defaults
//
// Everything here is a switch returning a string literal: the literals live in the
// BIOS ROM. (A table of strings would be a global array, and global arrays live in
// RAM, which the memory test wipes: see README.)
//
////////////////////////////////////////////////////////////////////////////////////////

int *setting_name (int id)
{
    switch (id)
    {
        case S_TIMEFMT:    return "Time Format";
        case S_DATEFMT:    return "Date Format";
        case S_QUICKPOST:  return "Quick Power On Self Test";
        case S_MEMTEST:    return "Memory Test";
        case S_BOOTDELAY:  return "Boot Delay";
        case S_BOOT1:      return "First Boot Device";
        case S_BOOT2:      return "Second Boot Device";
        case S_BOOT3:      return "Third Boot Device";
        case S_BOOT4:      return "Fourth Boot Device";
        case S_KBD:        return "v32io Keyboard Support";
        case S_KBDPORT:    return "Keyboard Port";
        case S_PADNAV:     return "Gamepad Navigation";
        case S_REPEAT:     return "Key Repeat Rate";
        case S_BEEP:       return "POST Beep";
        case S_TICK:       return "Memory Test Tick";
        case S_VOLUME:     return "BIOS Sound Volume";
        case S_CHIME:      return "Startup Chime";
        case S_HDD:        return "Hard Drive Sounds";
    }
    return "";
}

int setting_choices (int id)
{
    switch (id)
    {
        case S_TIMEFMT:    return 2;
        case S_DATEFMT:    return 3;
        case S_QUICKPOST:  return 2;
        case S_MEMTEST:    return 3;
        case S_BOOTDELAY:  return 6;
        case S_BOOT1:      return NUM_DEVICES;
        case S_BOOT2:      return NUM_DEVICES;
        case S_BOOT3:      return NUM_DEVICES;
        case S_BOOT4:      return NUM_DEVICES;
        case S_KBD:        return 2;
        case S_KBDPORT:    return 4;
        case S_PADNAV:     return 2;
        case S_REPEAT:     return 3;
        case S_BEEP:       return 2;
        case S_TICK:       return 2;
        case S_VOLUME:     return 5;
        case S_CHIME:      return 2;
        case S_HDD:        return 2;
    }
    return 1;
}

static int *enabled_text (int value)
{
    if (value == 0)
    {
        return "Disabled";
    }
    return "Enabled";
}

int *setting_choice_text (int id, int value)
{
    switch (id)
    {
        case S_TIMEFMT:
            if (value == 0) { return "24 hour"; }
            return "12 hour";

        case S_DATEFMT:
            if (value == 0) { return "MM/DD/YYYY"; }
            if (value == 1) { return "DD/MM/YYYY"; }
            return "YYYY-MM-DD";

        case S_MEMTEST:
            if (value == MEMTEST_FULL)  { return "Full"; }
            if (value == MEMTEST_QUICK) { return "Quick"; }
            return "Disabled";

        case S_BOOTDELAY:
            if (value == 0) { return "0 sec"; }
            if (value == 1) { return "1 sec"; }
            if (value == 2) { return "2 sec"; }
            if (value == 3) { return "3 sec"; }
            if (value == 4) { return "5 sec"; }
            return "10 sec";

        case S_BOOT1:
        case S_BOOT2:
        case S_BOOT3:
        case S_BOOT4:
            if (value == DEV_CART) { return "CART:"; }
            if (value == DEV_MEM)  { return "MEM:"; }
            if (value == DEV_ROM)  { return "BIOS:"; }
            if (value == DEV_HOST) { return "DISK:"; }
            return "Disabled";

        case S_KBDPORT:
            if (value == 0) { return "Gamepad 1"; }
            if (value == 1) { return "Gamepad 2"; }
            if (value == 2) { return "Gamepad 3"; }
            return "Gamepad 4";

        case S_REPEAT:
            if (value == 0) { return "Slow"; }
            if (value == 1) { return "Normal"; }
            return "Fast";

        case S_VOLUME:
            if (value == 0) { return "Off"; }
            if (value == 1) { return "25%"; }
            if (value == 2) { return "50%"; }
            if (value == 3) { return "75%"; }
            return "100%";
    }

    // everything left is a plain Disabled / Enabled
    return enabled_text (value);
}

int *setting_help (int id)
{
    switch (id)
    {
        case S_TIMEFMT:
            return "How the clock is shown. The console's clock is the host\n"
                   "computer's: it can be shown here, but not set.";
        case S_DATEFMT:
            return "How the date is shown. The date is the host computer's\n"
                   "and cannot be set from the console.";
        case S_QUICKPOST:
            return "Enabled: the POST screen does not pause between the lines\n"
                   "of the device list.";
        case S_MEMTEST:
            return "Full: patterns and address test, 4096kW, ESC skips it.\n"
                   "Quick: patterns only, much faster. Disabled: no test.";
        case S_BOOTDELAY:
            return "How long the finished POST screen waits for DEL or F8\n"
                   "before booting.";
        case S_BOOT1:
        case S_BOOT2:
        case S_BOOT3:
        case S_BOOT4:
            return "Where the BIOS looks for something to boot, in this order:\n"
                   "CART cartridge, MEM card, DISK host disk, BIOS V32DOS ROM";
        case S_KBD:
            return "Enabled: read a v32io keyboard (v32kbd device or hardware\n"
                   "adaptor) on the keyboard port, for DEL, F8 and menus.";
        case S_KBDPORT:
            return "The gamepad port the v32io keyboard is plugged into. Only\n"
                   "a keyboard belongs there: a gamepad sends nonsense keys.";
        case S_PADNAV:
            return "Enabled: the gamepad can enter SETUP (START) and the boot\n"
                   "menu (Y), and move through the menus.";
        case S_REPEAT:
            return "How fast a held key repeats. The keyboard device sends\n"
                   "no repeat of its own, so the BIOS makes it.";
        case S_BEEP:
            return "Enabled: a short beep when POST completes without\n"
                   "trouble; an error always gets its own beep.";
        case S_TICK:
            return "Enabled: the memory test ticks, steadily and quietly,\n"
                   "while it runs.";
        case S_VOLUME:
            return "The volume of the BIOS's own sounds. The cartridge always\n"
                   "starts with the console's normal volume.";
        case S_CHIME:
            return "Enabled: play the stock BIOS sound at power on.";
        case S_HDD:
            return "Enabled: a hard drive spins up at power on and rattles\n"
                   "when the card or a host disk is read or written, in the BIOS\n"
                   "and in V32DOS (CONFIG.SYS HDDSOUND=OFF turns it off there).";
    }
    return "";
}

// which = DEFAULTS_OPTIMIZED or DEFAULTS_FAILSAFE (the slow, quiet and careful ones)
int setting_default (int id, int which)
{
    int  safe      = (which == DEFAULTS_FAILSAFE);

    switch (id)
    {
        case S_TIMEFMT:    return 0;
        case S_DATEFMT:    return 0;
        case S_QUICKPOST:  return safe;
        case S_MEMTEST:    return MEMTEST_FULL;
        case S_BOOTDELAY:
            if (safe) { return 3; }
            return 1;
        case S_BOOT1:      return DEV_CART;
        case S_BOOT2:
            if (safe) { return DEV_NONE; }
            return DEV_MEM;
        case S_BOOT3:
            if (safe) { return DEV_NONE; }
            return DEV_ROM;
        case S_BOOT4:
            if (safe) { return DEV_NONE; }
            return DEV_HOST;
        case S_KBD:        return 1;
        case S_KBDPORT:    return KEYBOARD_PORT_DEFAULT;
        case S_PADNAV:     return 1;
        case S_REPEAT:
            if (safe) { return 0; }
            return 1;
        case S_BEEP:       return 1;
        case S_TICK:
            if (safe) { return 0; }
            return 1;
        case S_VOLUME:
            if (safe) { return 2; }
            return 4;
        case S_CHIME:      return 0;
        case S_HDD:
            if (safe) { return 0; }
            return 1;
    }
    return 0;
}

int delay_seconds (int choice)
{
    switch (choice)
    {
        case 0:  return 0;
        case 1:  return 1;
        case 2:  return 2;
        case 3:  return 3;
        case 4:  return 5;
    }
    return 10;
}

int repeat_frames (int choice)
{
    if (choice == 0)
    {
        return REPEAT_RATE_SLOW;
    }
    if (choice == 1)
    {
        return REPEAT_RATE_NORMAL;
    }
    return REPEAT_RATE_FAST;
}

float volume_level (int choice)
{
    switch (choice)
    {
        case 0:  return 0.0;
        case 1:  return 0.25;
        case 2:  return 0.5;
        case 3:  return 0.75;
    }
    return 1.0;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the Settings object
//
void settings_load_defaults (Settings *self, int which)
{
    int  id        = 0;

    for (id        = 0;
         id       <  NUM_SETTINGS;
         id        = id + 1)
    {
        self->v[id]      = setting_default (id, which);
    }
}

int settings_get (Settings *self, int id)
{
    return self->v[id];
}

// the setting that holds boot slot `order` (0 to BOOT_SLOTS - 1): the first three are consecutive, the fourth
// was added at the end of the list
int boot_setting (int order)
{
    if (order >= 3)
    {
        return S_BOOT4;
    }
    return S_BOOT1 + order;
}

void settings_set (Settings *self, int id, int value)
{
    self->v[id]          = value;
}

void settings_change (Settings *self, int id, int direction)
{
    int  count     = setting_choices (id);
    int  value     = self->v[id] + direction;

    if (value     <  0)
    {
        value      = count - 1;
    }
    if (value     >= count)
    {
        value      = 0;
    }
    self->v[id]          = value;
}

void settings_copy_from (Settings *self, Settings *other)
{
    int  id        = 0;

    for (id        = 0;
         id       <  NUM_SETTINGS;
         id        = id + 1)
    {
        self->v[id]      = other->v[id];
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// The settings block of a partitioned card (docs/BOOT.md), words 24-87:
//
//   0  magic "V32C"      1  version (1)      2  n, the number of settings stored
//   3 ... 3+n-1  the settings, each the index of a choice (settings above n keep their defaults)
//   59-62  reserved, 0   63  checksum: the sum of words 1-62
//
// load_card() takes what is there if the block is whole (magic, version, count, checksum)
// and each value is a choice that exists; a value that is not one keeps its default.
// save_card() writes the whole block, keeping the settings above NUM_SETTINGS that a sound block on the card holds. Neither touches a card that is not a partitioned
// V32DOS card: Hardware::detect_card() has to have said so.
//
int settings_load_card (Settings *self)
{
    int  *card      = (int *) ADDR_MEMCARD;
    int  *block     = card + CARD_SETTINGS_AT;
    int   sum       = 0;
    int   count     = 0;
    int   index     = 0;

    if (read_port (PORT_MEM_CONNECTED) == 0)
    {
        return FALSE;
    }
    if ((card[20] != CARD_MAGIC) || (card[21] != CARD_VERSION_PART) ||
        (block[0]  != CARD_SETTINGS_MAGIC) || (block[1] != 1))
    {
        return FALSE;
    }
    for (index = 1; index < (CARD_SETTINGS_WORDS - 1); index = index + 1)
    {
        sum         = sum + block[index];
    }
    count           = block[2];
    if ((sum != block[CARD_SETTINGS_WORDS - 1]) || (count < 0) || (count > CARD_SETTINGS_MAX))
    {
        return FALSE;
    }
    if (count > NUM_SETTINGS)
    {
        count       = NUM_SETTINGS;
    }
    for (index = 0; index < count; index = index + 1)
    {
        if ((block[3 + index] >= 0) && (block[3 + index] < setting_choices (index)))
        {
            self->v[index] = block[3 + index];
        }
    }
    return TRUE;
}

int settings_save_card (Settings *self)
{
    int  *card      = (int *) ADDR_MEMCARD;
    int  *block     = card + CARD_SETTINGS_AT;
    int   sum       = 0;
    int   index     = 0;
    int   count     = NUM_SETTINGS;

    if (read_port (PORT_MEM_CONNECTED) == 0)
    {
        return FALSE;
    }
    if ((card[20] != CARD_MAGIC) || (card[21] != CARD_VERSION_PART) ||
        (card[22] != CARD_BOOT_AT))
    {
        return FALSE;
    }

    // Settings this BIOS does not know (another firmware's, or a newer BIOS's: docs/BOOT.md gives the ranges) are
    // kept: when the block on the card is sound, its words from NUM_SETTINGS up to its own count stay as they are.
    if ((block[0] == CARD_SETTINGS_MAGIC) && (block[1] == 1))
    {
        for (index = 1; index < (CARD_SETTINGS_WORDS - 1); index = index + 1)
        {
            sum     = sum + block[index];
        }
        if ((sum == block[CARD_SETTINGS_WORDS - 1]) && (block[2] > NUM_SETTINGS) &&
            (block[2] <= CARD_SETTINGS_MAX))
        {
            count   = block[2];
        }
        sum         = 0;
    }

    block[0]        = CARD_SETTINGS_MAGIC;
    block[1]        = 1;
    block[2]        = count;
    for (index = 0; index < NUM_SETTINGS; index = index + 1)
    {
        block[3 + index] = self->v[index];
    }
    for (index = count; index < (CARD_SETTINGS_WORDS - 4); index = index + 1)
    {
        block[3 + index] = 0;
    }
    block[CARD_SETTINGS_WORDS - 4] = 0;
    for (index = 1; index < (CARD_SETTINGS_WORDS - 1); index = index + 1)
    {
        sum         = sum + block[index];
    }
    block[CARD_SETTINGS_WORDS - 1] = sum;
    return TRUE;
}

int settings_same_as (Settings *self, Settings *other)
{
    int  id        = 0;

    for (id        = 0;
         id       <  NUM_SETTINGS;
         id        = id + 1)
    {
        if (self->v[id] != other->v[id])
        {
            return FALSE;
        }
    }
    return TRUE;
}
