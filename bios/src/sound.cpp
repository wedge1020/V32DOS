////////////////////////////////////////////////////////////////////////////////////////
//
// sound.cpp - the BIOS's sounds. See sound.hpp.
//
////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////
//
// init(): the loop points of the BIOS sound are those of the TICK cell. Only the
// channel that buzzes turns looping on, so the one-shots that share the sound are not
// affected.
//
void Sound::init (Settings *settings)
{
    buzzing        = FALSE;

    select_sound         (BIOS_SOUND);
    set_sound_loop       (FALSE);
    set_sound_loop_start (SND_TICK_LOOP_START);
    set_sound_loop_end   (SND_TICK_LOOP_END);

    apply (settings);
}

void Sound::apply (Settings *settings)
{
    enabled_tick   = settings->get (S_TICK);
    enabled_beep   = settings->get (S_BEEP);
    set_global_volume (volume_level (settings->get (S_VOLUME)));
}

////////////////////////////////////////////////////////////////////////////////////////
//
// play_cell(): (re)start a channel on the BIOS sound at the start of a cell.
//
// A sound can only be given to a channel that is stopped, and playing a channel always
// starts it at sample 0 (and with the sound's own loop setting), so the position, the
// loop and the speed are written AFTER the play command. The SPU mixes once per frame,
// after the CPU has run, so nothing is heard from the wrong place.
//
void Sound::play_cell (int channel, int start, int loop, float speed, float volume)
{
    stop_channel          (channel);
    assign_channel_sound  (channel, BIOS_SOUND);
    select_channel        (channel);
    set_channel_volume    (volume);
    play_channel          (channel);
    set_channel_position  (start);
    set_channel_loop      (loop);
    set_channel_speed     (speed);
}

void Sound::buzz_start (float speed)
{
    if (enabled_tick == 0)
    {
        return;
    }
    play_cell (CHANNEL_TICK, SND_TICK_START, TRUE, speed, MEMTEST_TICK_VOLUME);
    buzzing        = TRUE;
}

void Sound::buzz_speed (float speed)
{
    if (buzzing    == FALSE)
    {
        return;
    }
    select_channel    (CHANNEL_TICK);
    set_channel_speed (speed);
}

void Sound::buzz_stop (void)
{
    if (buzzing    == FALSE)
    {
        return;
    }
    stop_channel (CHANNEL_TICK);
    buzzing        = FALSE;
}

void Sound::beep (void)
{
    if (enabled_beep == 0)
    {
        return;
    }
    play_cell (CHANNEL_FX, SND_BEEP_START, FALSE, 1.0, 1.0);
}

// an error always beeps, whatever SETUP says
void Sound::error_beep (void)
{
    play_cell (CHANNEL_FX, SND_ERROR_START, FALSE, 1.0, 1.0);
}

void Sound::chime (void)
{
    play_cell (CHANNEL_FX, SND_STOCK_START, FALSE, 1.0, 1.0);
}

void Sound::stop_all (void)
{
    stop_all_channels ();
    buzzing        = FALSE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// reset(): leave the SPU the way a cartridge expects to find it
//
void Sound::reset (void)
{
    int  channel   = 0;

    stop_all_channels ();
    for (channel   = 0;
         channel  <  sound_channels;
         channel   = channel + 1)
    {
        select_channel     (channel);
        set_channel_speed  (1.0);
        set_channel_volume (1.0);
        set_channel_loop   (FALSE);
    }

    // the BIOS sound's loop points are put back as the console had them
    select_sound         (BIOS_SOUND);
    set_sound_loop       (FALSE);
    set_sound_loop_start (0);
    set_sound_loop_end   (SND_TOTAL_LENGTH - 1);

    set_global_volume (1.0);
    buzzing        = FALSE;
}
