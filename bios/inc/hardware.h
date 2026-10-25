#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// hardware.h - what is plugged into the console, and the clock
//
////////////////////////////////////////////////////////////////////////////////////////

// reads any I/O port by number (the CPU's IN instruction only takes a fixed port, so
// the instruction is assembled on the fly and called)
int  read_port  (int port);

typedef struct Hardware
{
        // cartridge
        int   cart_present;
        int   cart_words;         // program ROM size in words
        int   cart_textures;
        int   cart_sounds;

        // memory card
        int   card_present;
        int   card_blank;         // the signature is all zeroes
        int   card_label[21];     // the signature as text (printable characters only)
        int   card_parted;        // a partitioned card of layout v4: has a settings block and a boot sector
        int   card_boot_words;    // ...the boot sector's size in words
        int   card_image;         // ...and it holds a boot image

        // the four gamepad ports
        int   pad_present[4];
}
Hardware;

void hardware_detect (Hardware *self);
void hardware_detect_card (Hardware *self);
void hardware_read_card_layout (Hardware *self);


// the clock (the console reads the host computer's), as the parts people read
typedef struct Clock
{
        int   year;
        int   month;              // 1-12
        int   day;                // 1-31
        int   weekday;            // 0 = Sunday
        int   hours;
        int   minutes;
        int   seconds;
}
Clock;

void clock_read (Clock *self);


// text for the clock, in the formats SETUP offers
void  clock_date_text    (Clock *clock, int format, Text *out);
void  clock_time_text    (Clock *clock, int format, Text *out);
int  *weekday_name       (int weekday);
