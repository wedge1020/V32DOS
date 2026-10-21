#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// sound.hpp - the BIOS's sounds
//
// The BIOS has one sound (id -1): the stock BIOS sound followed by a few cells added
// by tools/mksound.py (positions in sounds.hpp). A "cell" is played by starting a
// channel on the BIOS sound and moving the channel to the cell's first sample.
//
//   channel 0   the memory test's tick: the TICK cell, looped, at a fixed speed and
//               (half) volume, MEMTEST_TICK_SPEED / MEMTEST_TICK_VOLUME in config.hpp
//   channel 1   one-shots: the beep, the error beep, the startup chime
//
// A channel keeps its speed (and volume) after it stops, and a cartridge that never sets
// them would inherit the BIOS's, so reset() puts both channels back at normal speed and
// volume before the cartridge starts.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  CHANNEL_TICK            0
#define  CHANNEL_FX              1
#define  BIOS_SOUND              -1

class Sound
{
    public:
        int    enabled_tick;     // SETUP: Memory Test Tick
        int    enabled_beep;     // SETUP: POST Beep
        int    buzzing;          // the tick channel is running

        void   init        (Settings *settings);
        void   apply       (Settings *settings);     // after SETUP changed something
        void   buzz_start  (float speed);
        void   buzz_speed  (float speed);
        void   buzz_stop   (void);
        void   beep        (void);
        void   error_beep  (void);
        void   chime       (void);
        void   stop_all    (void);
        void   reset       (void);                   // channels back to normal, for the cartridge

    private:
        void   play_cell   (int channel, int start, int loop, float speed, float volume);
};
