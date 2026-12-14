/* ****************************************************************************
 *  src/game.c -- the system calls for games (DOSAPI version 20)
 *
 *  A program that wants the whole screen, the gamepads and a few beeps gets
 *  them here, the same for one written in ASM, in C (CC) or built with v32mod:
 *
 *    gfx_begin()                  the screen is the program's: the text is put away (and given back by
 *                                 gfx_end, or when the program ends) and the screen is black
 *    gfx_end()                    the text screen again, as it was, the cursor where it was
 *    gfx_clear(color)             the whole screen one colour
 *    gfx_rect(x, y, w, h, color)  a filled rectangle, in pixels (640 x 360, 0,0 top left)
 *    gfx_text(x, y, s, color, scale)  a string in the BIOS font, a character 10 x 20 pixels times scale
 *    pad(port)                    the buttons held on a gamepad port, a bit each (DOS_PAD_*): -1 nothing there
 *    pad_frames(port, button)     for how many frames that button has been down: 0 up, 1 just pressed
 *    sound(channel, hz, frames)   a square-wave tone on one of 4 channels; hz 0 stops it, frames 0 sounds
 *                                 until stopped
 *    rnd(n)                       a random number 0..n-1 (n <= 0: any non-negative number)
 *
 *  and from before: frame() shows the frame and waits for the next one (60 a second), ticks() counts
 *  frames. A colour is 0..15 (the 16 colours of the text screen and of BASIC's SCREEN 9) or a
 *  Vircon32 colour, DOS_RGB(r, g, b), whose alpha byte makes it negative, so the two cannot be mixed up.
 *
 *  How: drawing goes straight to the GPU, whose frame buffer keeps what was drawn, so a program can
 *  redraw everything each frame (one clear is a single quad) or only what moved. A rectangle is the
 *  BIOS's solid block, one texel of it, scaled and tinted (BASIC's graphics, mod/gfx.h, do the same).
 *  The text screen's cells are blanked while the game runs, so the terminal draws nothing over it;
 *  their contents are kept and put back by gfx_end.
 *
 *  The v32kbd keyboard is not a gamepad, but it sits on a gamepad port: reading that port gives the
 *  keyboard's keys as the buttons (src/io.c keeps which keys are down), so a game that reads pad(0)
 *  works with a pad or a keyboard there:
 *      left  Left arrow, A        right  Right arrow, D       up  Up arrow, W      down  Down arrow, S
 *      A     Space, Z, J          B      X, K                 X   C, U             Y     V, I, Esc
 *      L     Q                    R      E                    START  Enter, P
 *
 *  Sound: the SPU only plays stored sounds, so a tone is the square wave the cartridge (or the BIOS)
 *  carries, played at the speed that gives the pitch, as BASIC's SOUND does (mod/snd.h). Game channels
 *  0..3 are SPU channels 1..4: BASIC's music has 0, the hard drive sounds 8.
 *
 *  Included by V32DOS.c after the line editor (it borrows le_origin to find the cursor).
 * ****************************************************************************/

#define GAME_REG_DOT   1537             /* a region id of ours on the BIOS texture (BASIC's is 1536) */
#define GAME_CHANNELS  4
#define GAME_SPU_FIRST 1
#define GAME_BASE_HZ   1378.125         /* the tone at speed 1: 44100 / 32 samples a cycle */
#define GAME_VOLUME    0.4

static int game_active = 0;             /* between gfx_begin and gfx_end */
static int game_dot_ready = 0;
static int game_saved[V32TERM_CELLS];   /* the text screen gfx_begin put away */
static int game_cur_y, game_cur_x;      /* ...and where its cursor was */
static int game_snd_ready = 0;
static int game_snd_until[GAME_CHANNELS];   /* frame a tone stops at; 0: not sounding, -1: until stopped */

/* the 16 colours, as the text screen has them by default (EGA / CGA) */
static int game_colors[16] = {
    DOS_RGB(0, 0, 0),       DOS_RGB(0, 0, 170),     DOS_RGB(0, 170, 0),     DOS_RGB(0, 170, 170),
    DOS_RGB(170, 0, 0),     DOS_RGB(170, 0, 170),   DOS_RGB(170, 85, 0),    DOS_RGB(170, 170, 170),
    DOS_RGB(85, 85, 85),    DOS_RGB(85, 85, 255),   DOS_RGB(85, 255, 85),   DOS_RGB(85, 255, 255),
    DOS_RGB(255, 85, 85),   DOS_RGB(255, 85, 255),  DOS_RGB(255, 255, 85),  DOS_RGB(255, 255, 255)
};

static int game_color(int c)
{
    if (c >= 0 && c < 16)
        return game_colors[c];
    return c;
}

static int game_gpu_room(void)
{
    asm { "in R0, GPU_RemainingPixels" }
}

static int game_gpu_region_x(void)
{
    asm { "in R0, GPU_RegionMinX" }
}

static int game_gpu_region_y(void)
{
    asm { "in R0, GPU_RegionMinY" }
}

static void game_dot(void)
{
    int x, y;

    if (game_dot_ready)
        return;
    select_texture(-1);
    select_region(20);                  /* the BIOS font's solid block */
    x = game_gpu_region_x();
    y = game_gpu_region_y();
    select_region(GAME_REG_DOT);
    define_region(x + 4, y + 10, x + 4, y + 10, x + 4, y + 10);
    game_dot_ready = 1;
}

/* ---- the screen ------------------------------------------------------------- */

static void api_gfx_rect(int x, int y, int w, int h, int color)
{
    if (w <= 0 || h <= 0)
        return;
    if (game_gpu_room() < w * h + 64)   /* past the frame's pixel budget the GPU drops draws: so do we */
        return;
    game_dot();
    select_texture(-1);
    select_region(GAME_REG_DOT);
    set_multiply_color(game_color(color));
    set_drawing_scale(w, h);
    draw_region_zoomed_at(x, y);
    set_drawing_scale(1.0, 1.0);
    set_multiply_color(color_white);
}

static void api_gfx_clear(int color)
{
    clear_screen(game_color(color));
}

static void api_gfx_text(int x, int y, char *s, int color, int scale)
{
    int x0 = x, c;

    if (scale < 1)
        scale = 1;
    select_texture(-1);
    set_multiply_color(game_color(color));
    if (scale > 1)
        set_drawing_scale(scale, scale);
    for (; *s != '\0'; s++) {
        c = *s & 255;
        if (c == '\n') {
            x = x0;
            y += 20 * scale;
            continue;
        }
        if (c != ' ' && game_gpu_room() >= 200 * scale * scale + 64) {
            select_region(c);
            if (scale > 1)
                draw_region_zoomed_at(x, y);
            else
                draw_region_at(x, y);
        }
        x += 10 * scale;
    }
    set_drawing_scale(1.0, 1.0);
    set_multiply_color(color_white);
}

static int api_gfx_begin(void)
{
    int i;

    if (game_active)
        return 1;
    v32term_flush();
    le_origin();                        /* where the cursor is (src/... V32DOS.c: a probe cell) */
    game_cur_y = le_y;
    game_cur_x = le_x;
    for (i = 0; i < V32TERM_CELLS; i++)
        game_saved[i] = v32term_want[i];
    api_term_text_blank();
    game_active = 1;
    clear_screen(color_black);
    return 1;
}

static void api_gfx_end(void)
{
    int i;

    if (!game_active)
        return;
    game_active = 0;
    while (kbd_pop() != 0)              /* the keys the game was played with are not typed at the prompt */
        ;
    for (i = 0; i < V32TERM_CELLS; i++)
        v32term_want[i] = game_saved[i];
    clear_screen(color_black);
    v32term_redraw();
    v32term_goto(game_cur_y, game_cur_x);
}

/* ---- the gamepads --------------------------------------------------------- */

/* the keys that press each button when the port is the keyboard's (0-terminated) */
static int game_keys[DOS_PAD_BUTTONS][4] = {
    { 3, 'a', 0 }, { 4, 'd', 0 }, { 1, 'w', 0 }, { 2, 's', 0 },     /* left right up down */
    { ' ', 'z', 'j', 0 }, { 'x', 'k', 0 }, { 'c', 'u', 0 }, { 'v', 'i', 27, 0 },   /* A B X Y (Esc is Y: the games' way out) */
    { 'q', 0 }, { 'e', 0 }, { 13, 'p', 0 }                          /* L R START */
};

/* frames the keyboard has held a button: the longest of its keys */
static int game_kbd_frames(int b)
{
    int i, f, best = 0;

    for (i = 0; game_keys[b][i] != 0; i++) {
        f = kbd_down_frames(game_keys[b][i]);
        if (f > best)
            best = f;
    }
    return best;
}

/* frames a gamepad button has been down (0: up), the gamepad selected */
static int game_hw_frames(int b)
{
    int v;

    if (b == 0)       v = gamepad_left();
    else if (b == 1)  v = gamepad_right();
    else if (b == 2)  v = gamepad_up();
    else if (b == 3)  v = gamepad_down();
    else if (b == 4)  v = gamepad_button_a();
    else if (b == 5)  v = gamepad_button_b();
    else if (b == 6)  v = gamepad_button_x();
    else if (b == 7)  v = gamepad_button_y();
    else if (b == 8)  v = gamepad_button_l();
    else if (b == 9)  v = gamepad_button_r();
    else              v = gamepad_button_start();
    return v > 0 ? v : 0;
}

static int api_pad_frames(int port, int button)
{
    int f;

    if (port < 0 || port > 3 || button < 0 || button >= DOS_PAD_BUTTONS)
        return 0;
    if (port == kbd_port && kbd_connected()) {
        kbd_update();
        return game_kbd_frames(button);
    }
    select_gamepad(port);
    f = gamepad_is_connected() ? game_hw_frames(button) : 0;
    select_gamepad(0);
    return f;
}

static int api_pad(int port)
{
    int b, bits = 0, kb;

    if (port < 0 || port > 3)
        return -1;
    kb = port == kbd_port && kbd_connected();
    if (kb)
        kbd_update();
    else {
        select_gamepad(port);
        if (!gamepad_is_connected()) {
            select_gamepad(0);
            return -1;
        }
    }
    for (b = 0; b < DOS_PAD_BUTTONS; b++)
        if ((kb ? game_kbd_frames(b) : game_hw_frames(b)) > 0)
            bits |= 1 << b;
    if (!kb)
        select_gamepad(0);
    return bits;
}

/* ---- sound ------------------------------------------------------------------- */

static void game_snd_setup(void)
{
    int snd, start, end, ch;

    if (game_snd_ready)
        return;
    snd = api_tone_sound(&start, &end);
    select_sound(snd);
    set_sound_loop_start(start);
    set_sound_loop_end(end);
    set_sound_loop(true);
    for (ch = 0; ch < GAME_CHANNELS; ch++) {
        assign_channel_sound(GAME_SPU_FIRST + ch, snd);
        select_channel(GAME_SPU_FIRST + ch);
        set_channel_loop(true);
        set_channel_volume(GAME_VOLUME);
        game_snd_until[ch] = 0;
    }
    game_snd_ready = 1;
}

static void api_sound(int channel, int hz, int frames)
{
    int spu;

    if (channel < 0 || channel >= GAME_CHANNELS)
        return;
    game_snd_setup();
    spu = GAME_SPU_FIRST + channel;
    if (hz <= 0) {
        stop_channel(spu);
        game_snd_until[channel] = 0;
        return;
    }
    if (hz < 20)
        hz = 20;
    select_channel(spu);
    set_channel_speed(hz / GAME_BASE_HZ);
    if (game_snd_until[channel] == 0)   /* a tone already sounding only changes pitch: no click */
        play_channel(spu);
    game_snd_until[channel] = frames > 0 ? kbd_frame_counter() + frames : -1;
}

/* every frame (os->frame, pad): stop the tones whose time is up */
static void game_pump(void)
{
    int ch, now;

    if (!game_snd_ready)
        return;
    now = kbd_frame_counter();
    for (ch = 0; ch < GAME_CHANNELS; ch++)
        if (game_snd_until[ch] > 0 && now >= game_snd_until[ch]) {
            stop_channel(GAME_SPU_FIRST + ch);
            game_snd_until[ch] = 0;
        }
}

static void game_silence(void)
{
    int ch;

    if (!game_snd_ready)
        return;
    for (ch = 0; ch < GAME_CHANNELS; ch++) {
        stop_channel(GAME_SPU_FIRST + ch);
        game_snd_until[ch] = 0;
    }
}

static int api_rnd(int n)
{
    int r = rand() & 0x7FFFFFFF;

    if (n <= 0)
        return r;
    return r % n;
}

/* a program ended (src/loader.c mod_run): whatever it left on is put back */
static void game_program_done(void)
{
    game_silence();
    api_gfx_end();
}
