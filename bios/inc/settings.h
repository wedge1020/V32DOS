#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// settings.h - what SETUP can change (the "CMOS")
//
// Every setting is a small number: an index into a list of choices. The names of the
// settings, of their choices and their help texts are looked up by number (settings.c),
// so SETUP's pages are just lists of setting numbers.
//
// The console has no battery-backed storage, so the settings are kept on the memory card:
// a partitioned card (the layout v32DOS makes, see docs/BOOT.md) has a settings block in
// its words 24-87. They are read from it at power-on and written to it by SETUP's "Save".
// Without such a card they live in RAM only, and "Save" keeps them until the next reset.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  S_TIMEFMT               0     // 24 hour / 12 hour
#define  S_DATEFMT               1     // MM/DD/YYYY, DD/MM/YYYY, YYYY-MM-DD
#define  S_QUICKPOST             2     // Disabled / Enabled
#define  S_MEMTEST               3     // Full / Quick / Disabled
#define  S_BOOTDELAY             4     // 0 1 2 3 5 10 seconds
#define  S_BOOT1                 5     // first boot device:  DEV_NONE / DEV_CART / DEV_MEM / DEV_ROM / DEV_HOST
#define  S_BOOT2                 6
#define  S_BOOT3                 7
#define  S_KBD                   8     // v32io keyboard: Disabled / Enabled
#define  S_KBDPORT               9     // Gamepad 1 ... 4
#define  S_PADNAV                10    // navigate with a gamepad: Disabled / Enabled
#define  S_REPEAT                11    // key repeat: Slow / Normal / Fast
#define  S_BEEP                  12    // POST beep: Disabled / Enabled
#define  S_TICK                  13    // memory test tick: Disabled / Enabled
#define  S_VOLUME                14    // Off / 25% / 50% / 75% / 100%
#define  S_CHIME                 15    // startup chime (the stock BIOS sound): Disabled / Enabled
#define  S_BOOT4                 16    // fourth boot device (at the end, so that the settings a card holds keep their meaning)
#define  S_HDD                   17    // hard drive sounds (power on, access): Disabled / Enabled (added at the end, like S_BOOT4)
#define  NUM_SETTINGS            18
#define  BOOT_SLOTS              4     // the boot order: S_BOOT1 S_BOOT2 S_BOOT3 S_BOOT4 (see boot_setting)

#define  MEMTEST_FULL            0
#define  MEMTEST_QUICK           1
#define  MEMTEST_OFF             2

#define  DEFAULTS_OPTIMIZED      0
#define  DEFAULTS_FAILSAFE       1

// names and texts, by setting number
int  *setting_name         (int id);
int   setting_choices      (int id);
int  *setting_choice_text  (int id, int value);
int  *setting_help         (int id);
int   setting_default      (int id, int which);

// what a choice means
int   delay_seconds        (int choice);       // boot delay choice -> seconds
int   repeat_frames        (int choice);       // key repeat choice -> frames between repeats
float volume_level         (int choice);       // volume choice -> SPU global volume

typedef struct Settings
{
        int  v[NUM_SETTINGS];
}
Settings;

void settings_load_defaults (Settings *self, int which);
int settings_get (Settings *self, int id);
int boot_setting (int order);                    // the setting of boot slot 0 .. BOOT_SLOTS - 1
void settings_set (Settings *self, int id, int value);
void settings_change (Settings *self, int id, int direction);  // wraps around
void settings_copy_from (Settings *self, Settings *other);
int settings_same_as (Settings *self, Settings *other);
int settings_load_card (Settings *self);  // from the memory card's settings block; TRUE if it had them
int settings_save_card (Settings *self);  // to it; FALSE if the card has no such block (or none)

