#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// sound.h - the BIOS's sounds
//
// The BIOS has one sound (id -1): the stock BIOS sound followed by a few cells added
// by tools/mksound.py (positions in sounds.h). A "cell" is played by starting a
// channel on the BIOS sound and moving the channel to the cell's first sample.
//
//   channel 0   the memory test's tick: the TICK cell, looped, at a fixed speed and
//               (half) volume, MEMTEST_TICK_SPEED / MEMTEST_TICK_VOLUME in config.h
//   channel 1   one-shots: the beep, the error beep, the startup chime
//
// A channel keeps its speed (and volume) after it stops, and a cartridge that never sets
// them would inherit the BIOS's, so reset() puts both channels back at normal speed and
// volume before the cartridge starts.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  CHANNEL_TICK            0
#define  CHANNEL_FX              1
#define  CHANNEL_HDD             2     // the hard drive's spin-up, seeks and clicks (the HDD cells)
#define  BIOS_SOUND              -1

typedef struct Sound
{
        int    enabled_tick;     // SETUP: Memory Test Tick
        int    enabled_beep;     // SETUP: POST Beep
        int    buzzing;          // the tick channel is running
        int    enabled_hdd;      // SETUP: Hard Drive Sounds
        int    hdd_last;         // the frame of the drive's last sound
        int    hdd_up_until;     // the frame its spin-up ends (accesses are not heard before)
}
Sound;

void sound_init (Sound *self, Settings *settings);
void sound_apply (Sound *self, Settings *settings);  // after SETUP changed something
void sound_buzz_start (Sound *self, float speed);
void sound_buzz_speed (Sound *self, float speed);
void sound_buzz_stop (Sound *self);
void sound_beep (Sound *self);
void sound_error_beep (Sound *self);
void sound_chime (Sound *self);
void sound_hdd_spinup (Sound *self);  // the power on
void sound_hdd_access (Sound *self);  // a read or write of the card or a host disk: a seek, or a click when close to the last
void sound_stop_all (Sound *self);
void sound_reset (Sound *self);  // channels back to normal, for the cartridge
void sound_play_cell (Sound *self, int channel, int start, int loop, float speed, float volume);

