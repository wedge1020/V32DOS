////////////////////////////////////////////////////////////////////////////////////////
//
// bios.c - the parts of the BIOS object that are used everywhere
//
////////////////////////////////////////////////////////////////////////////////////////

void bios_init (Bios *self)
{
    settings_load_defaults (&self->settings, DEFAULTS_OPTIMIZED);
    hostdev_init (&self->host);
    hardware_detect (&self->hardware);
    settings_load_card (&self->settings);          // what SETUP saved on the memory card, if there is one

    self->warm           = FALSE;
    self->p_phase        = POST_PHASE_LOGO;
    self->p_lines        = 0;
    self->p_errors       = 0;
    self->p_want         = POST_BOOT;
    self->p_wanted       = FALSE;
    self->p_countdown    = 0;
    self->p_note         = PN_NONE;

    input_init (&self->input, &self->settings);
    sound_init (&self->sound, &self->settings);
    clock_read (&self->clock);
}

// the start of every frame of a screen other than POST's
void bios_new_frame (Bios *self)
{
    ui_begin       ();
    input_poll (&self->input);
}
