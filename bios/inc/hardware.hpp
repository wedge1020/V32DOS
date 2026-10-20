#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// hardware.hpp - what is plugged into the console, and the clock
//
////////////////////////////////////////////////////////////////////////////////////////

// reads any I/O port by number (the CPU's IN instruction only takes a fixed port, so
// the instruction is assembled on the fly and called)
int  read_port  (int port);

class Hardware
{
    public:
        // cartridge
        int   cart_present;
        int   cart_words;         // program ROM size in words
        int   cart_textures;
        int   cart_sounds;

        // memory card
        int   card_present;
        int   card_blank;         // the signature is all zeroes
        int   card_label[21];     // the signature as text (printable characters only)

        // the four gamepad ports
        int   pad_present[4];

        void  detect      (void);
        void  detect_card (void);
};

// the clock (the console reads the host computer's), as the parts people read
class Clock
{
    public:
        int   year;
        int   month;              // 1-12
        int   day;                // 1-31
        int   weekday;            // 0 = Sunday
        int   hours;
        int   minutes;
        int   seconds;

        void  read ();
};

// text for the clock, in the formats SETUP offers
void  clock_date_text    (Clock *clock, int format, Text *out);
void  clock_time_text    (Clock *clock, int format, Text *out);
int  *weekday_name       (int weekday);
