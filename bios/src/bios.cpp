////////////////////////////////////////////////////////////////////////////////////////
//
// bios.cpp - the parts of the BIOS object that are used everywhere
//
////////////////////////////////////////////////////////////////////////////////////////

void Bios::init (void)
{
    settings.load_defaults (DEFAULTS_OPTIMIZED);

    warm           = FALSE;
    p_phase        = POST_PHASE_LOGO;
    p_lines        = 0;
    p_errors       = 0;
    p_want         = POST_BOOT;
    p_wanted       = FALSE;
    p_countdown    = 0;
    p_note         = PN_NONE;

    input.init     (&settings);
    sound.init     (&settings);
    hardware.detect ();
    clock.read     ();
}

// the start of every frame of a screen other than POST's
void Bios::new_frame (void)
{
    ui_begin       ();
    input.poll     ();
}
