////////////////////////////////////////////////////////////////////////////////////////
//
// sound.c - the BIOS's sounds. See sound.h.
//
////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////
//
// init(): the loop points of the BIOS sound are those of the TICK cell. Only the
// channel that buzzes turns looping on, so the one-shots that share the sound are not
// affected.
//
void sound_init (Sound *self, Settings *settings)
{
    self->buzzing        = FALSE;
    self->hdd_last       = -1000;
    self->hdd_up_until   = 0;

    select_sound         (BIOS_SOUND);
    set_sound_loop       (FALSE);
    set_sound_loop_start (SND_TICK_LOOP_START);
    set_sound_loop_end   (SND_TICK_LOOP_END);

    sound_apply (self, settings);
}

void sound_apply (Sound *self, Settings *settings)
{
    self->enabled_tick   = settings_get (settings, S_TICK);
    self->enabled_beep   = settings_get (settings, S_BEEP);
    self->enabled_hdd    = settings_get (settings, S_HDD);
    set_global_volume (volume_level (settings_get (settings, S_VOLUME)));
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
void sound_play_cell (Sound *self, int channel, int start, int loop, float speed, float volume)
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

void sound_buzz_start (Sound *self, float speed)
{
    if (self->enabled_tick == 0)
    {
        return;
    }
    sound_play_cell (self, CHANNEL_TICK, SND_TICK_START, TRUE, speed, MEMTEST_TICK_VOLUME);
    self->buzzing        = TRUE;
}

void sound_buzz_speed (Sound *self, float speed)
{
    if (self->buzzing    == FALSE)
    {
        return;
    }
    select_channel    (CHANNEL_TICK);
    set_channel_speed (speed);
}

void sound_buzz_stop (Sound *self)
{
    if (self->buzzing    == FALSE)
    {
        return;
    }
    stop_channel (CHANNEL_TICK);
    self->buzzing        = FALSE;
}

void sound_beep (Sound *self)
{
    if (self->enabled_beep == 0)
    {
        return;
    }
    sound_play_cell (self, CHANNEL_FX, SND_BEEP_START, FALSE, 1.0, 1.0);
}

// an error always beeps, whatever SETUP says
void sound_error_beep (Sound *self)
{
    sound_play_cell (self, CHANNEL_FX, SND_ERROR_START, FALSE, 1.0, 1.0);
}

void sound_chime (Sound *self)
{
    sound_play_cell (self, CHANNEL_FX, SND_STOCK_START, FALSE, 1.0, 1.0);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// The hard drive: spinup() at power on, access() whenever the card or a host disk is read or
// written. Never blocks: a play is a few register writes. A tight loop of reads makes one
// sound, not a hundred: a new one starts only when the frame counter has moved on (a SEEK
// after HDD_SEEK_GAP frames of quiet, a CLICK after HDD_CLICK_GAP) and not while the
// drive is still spinning up.
//
void sound_hdd_spinup (Sound *self)
{
    if (self->enabled_hdd == 0)
    {
        return;
    }
    sound_play_cell (self, CHANNEL_HDD, SND_HDD_UP_START, FALSE, 1.0, HDD_VOLUME);
    self->hdd_last       = get_frame_counter ();
    self->hdd_up_until   = self->hdd_last + (SND_HDD_UP_LENGTH / 735);
}

void sound_hdd_access (Sound *self)
{
    int  now       = 0;
    int  since     = 0;

    if (self->enabled_hdd == 0)
    {
        return;
    }
    now            = get_frame_counter ();
    since          = now - self->hdd_last;
    if ((now - self->hdd_up_until) < 0)
    {
        return;
    }
    if ((since >= HDD_SEEK_GAP) || (since < 0))
    {
        sound_play_cell (self, CHANNEL_HDD, SND_HDD_SEEK_START, FALSE, 1.0, HDD_VOLUME);
    }
    else if (since >= HDD_CLICK_GAP)
    {
        sound_play_cell (self, CHANNEL_HDD, SND_HDD_CLICK_START, FALSE, 1.0, HDD_VOLUME);
    }
    else
    {
        return;
    }
    self->hdd_last       = now;
}

void sound_stop_all (Sound *self)
{
    stop_all_channels ();
    self->buzzing        = FALSE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// reset(): leave the SPU the way a cartridge expects to find it
//
void sound_reset (Sound *self)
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
    self->buzzing        = FALSE;
}
