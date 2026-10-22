/* ****************************************************************************
 *  src/snd.c -- PLAY, SOUND and BEEP for the BASIC interpreter
 *
 *  The Vircon32 SPU does not synthesize: it plays sounds that are stored in
 *  the cartridge. So the cart carries ONE sound, a square wave (tone.wav,
 *  "#sound SND_TONE" in v32dos.c) that is looped on a channel, and every
 *  note is that sound played at a different speed. The SPU takes the speed
 *  as a float (0..128), so any pitch is available.
 *
 *  tone.wav is SND_CYCLE samples per cycle, SND_CYCLES cycles, plus one more
 *  cycle of padding. The loop is [0, SND_LOOP_END] = a whole number of
 *  cycles, so it repeats with no click. Played at speed 1 it sounds
 *  SND_BASE_HZ, so:  speed = frequency / SND_BASE_HZ.
 *
 *  Notes go through a queue and are started from snd_pump(), which runs at
 *  most once per frame and is called between BASIC lines and from every
 *  place that waits for a key. That is what makes MB (background) work:
 *  PLAY just fills the queue and the program goes on. Times are kept as
 *  fractions of frames, so the tempo is right on average even though a note
 *  can only start on a frame boundary (notes shorter than a frame are
 *  merged: the last one wins).
 *
 *  The PLAY language is QBasic's: A-G with # + -, optional length and dots;
 *  On < >; Ln; Tn; Pn; Nn; MN ML MS (note articulation); MF MB (wait or
 *  not). Spaces and ; are ignored.
 *
 *  This file is #included by v32dos.c after io.c (kbd_update) and before
 *  basic.c, and needs the SDK's audio.h and v32term.
 * ****************************************************************************/

#include "audio.h"

#define SND_CHANNEL   0
#define SND_CYCLE     32            /* samples in one cycle of tone.wav */
#define SND_CYCLES    40            /* cycles in the looped part */
#define SND_LOOP_END  1280          /* SND_CYCLE * SND_CYCLES */
#define SND_BASE_HZ   1378.125      /* 44100 / SND_CYCLE */
#define SND_VOLUME    0.4
#define SND_QUEUE     512
#define SND_FPS       60.0

static float snd_q_freq[SND_QUEUE];     /* Hz, 0 = a rest */
static float snd_q_len[SND_QUEUE];      /* frames the event takes */
static float snd_q_on[SND_QUEUE];       /* frames of it that sound */
static int snd_qhead = 0;
static int snd_qcount = 0;

static int snd_sound = 0;               /* the sound the tone is in: the cart's SND_TONE, or the BIOS's (-1) */
static int snd_at = 0;                  /* where the tone starts in it */
static int snd_ready = 0;               /* the channel is set up */
static int snd_active = 0;              /* something is queued or sounding */
static int snd_last = -1;               /* frame of the last pump */
static int snd_base = 0;                /* frame that time 0 is */
static float snd_tail = 0;              /* when the queued events end */
static float snd_head_at = 0;           /* when the next event starts */
static float snd_off_at = 0;            /* when the sounding note stops */
static int snd_sounding = 0;

/* the PLAY state (it lasts from one PLAY to the next) */
static int snd_octave = 4;
static int snd_tempo = 120;
static int snd_length = 4;
static int snd_mode = 1;                /* 0 staccato, 1 normal, 2 legato */
static int snd_fg = 1;                  /* MF (wait) rather than MB */

static float snd_oct0[12] = {
    32.7032, 34.6478, 36.7081, 38.8909, 41.2034, 43.6535,
    46.2493, 48.9994, 51.9131, 55.0000, 58.2705, 61.7354
};

static int snd_frame(void)
{
    asm { "in R0, TIM_FrameCounter" }
}

static void snd_setup(void)
{
    if (snd_ready)
        return;
    if (dos_in_bios() && bios_tone_end > 0) {
        /* running from the BIOS, maybe with no cartridge: the BIOS's own sound holds the
         * same square wave, at [bios_tone_start, bios_tone_end] */
        snd_sound = -1;
        snd_at = bios_tone_start;
        select_sound(-1);
        set_sound_loop_start(bios_tone_start);
        set_sound_loop_end(bios_tone_end);
    } else {
        snd_sound = SND_TONE;
        snd_at = 0;
        select_sound(SND_TONE);
        set_sound_loop_start(0);
        set_sound_loop_end(SND_LOOP_END);
    }
    set_sound_loop(true);
    assign_channel_sound(SND_CHANNEL, snd_sound);
    select_channel(SND_CHANNEL);
    set_channel_loop(true);
    set_channel_volume(SND_VOLUME);
    snd_ready = 1;
}

static void snd_silence(void)
{
    if (snd_ready && snd_sounding)
        stop_channel(SND_CHANNEL);
    snd_sounding = 0;
}

/* Forget everything queued, stop the sound, and go back to the QBasic
 * defaults for the next program. */
static void snd_stop(void)
{
    snd_silence();
    snd_qhead = 0;
    snd_qcount = 0;
    snd_active = 0;
    snd_tail = 0;
    snd_octave = 4;
    snd_tempo = 120;
    snd_length = 4;
    snd_mode = 1;
    snd_fg = 1;
}

/* Called as often as convenient; does its work once per frame. */
static void snd_pump(void)
{
    int f, started;
    float t, freq, on;

    if (!snd_active)
        return;
    f = snd_frame();
    if (f == snd_last)
        return;
    snd_last = f;
    t = f - snd_base;

    started = 0;
    freq = 0;
    on = 0;
    while (snd_qcount > 0 && snd_head_at <= t) {
        freq = snd_q_freq[snd_qhead];
        on = snd_q_on[snd_qhead];
        snd_off_at = snd_head_at + on;
        snd_head_at = snd_head_at + snd_q_len[snd_qhead];
        snd_qhead = (snd_qhead + 1) % SND_QUEUE;
        snd_qcount--;
        started = 1;
    }
    if (started) {
        if (freq > 0 && snd_off_at > t) {
            snd_setup();
            select_channel(SND_CHANNEL);
            set_channel_speed(freq / SND_BASE_HZ);
            play_channel(SND_CHANNEL);          /* (a play starts at 0: so the position is after it) */
            set_channel_position(snd_at);
            set_channel_loop(true);
            snd_sounding = 1;
        } else
            snd_silence();
    } else if (snd_sounding && t >= snd_off_at)
        snd_silence();
    if (snd_qcount == 0 && t >= snd_tail) {
        snd_silence();
        snd_active = 0;
    }
}

/* Wait until everything queued has been played. */
static void snd_wait(void)
{
    while (snd_active) {
        v32term_frame();
        snd_pump();
        if (kbd_connected())
            kbd_update();               /* keys pressed meanwhile are kept */
    }
}

static void snd_add(float freq, float frames, float on)
{
    int slot;

    while (snd_qcount >= SND_QUEUE) {       /* a full queue: wait for room */
        v32term_frame();
        snd_pump();
        if (kbd_connected())
            kbd_update();
    }
    if (!snd_active) {                      /* idle: time 0 is now */
        snd_base = snd_frame();
        snd_tail = 0;
        snd_head_at = 0;
        snd_last = -1;
        snd_active = 1;
    }
    slot = (snd_qhead + snd_qcount) % SND_QUEUE;
    snd_q_freq[slot] = freq;
    snd_q_len[slot] = frames;
    snd_q_on[slot] = on;
    snd_qcount++;
    if (snd_qcount == 1)
        snd_head_at = snd_tail;
    snd_tail = snd_tail + frames;
}

/* the frequency of semitone n, counted from C in octave 0 */
static float snd_hz(int n)
{
    float hz;
    int oct = 0;

    while (n < 0) {
        n = n + 12;
        oct--;
    }
    hz = snd_oct0[n % 12];
    oct = oct + n / 12;
    while (oct > 0) {
        hz = hz * 2;
        oct--;
    }
    while (oct < 0) {
        hz = hz / 2;
        oct++;
    }
    return hz;
}

/* a whole number at *i (at least one digit), or -1 */
static int snd_num(char *s, int *i)
{
    int n = 0, any = 0;

    while (s[*i] >= '0' && s[*i] <= '9') {
        n = n * 10 + (s[*i] - '0');
        (*i)++;
        any = 1;
        if (n > 100000)
            n = 100000;
    }
    return any ? n : -1;
}

/* frames of a note of length l (1..64) with dots */
static float snd_frames(int l, int dots)
{
    float seconds, add, f;

    seconds = 240.0 / (snd_tempo * l);
    f = seconds;
    add = seconds;
    while (dots > 0) {
        add = add / 2;
        f = f + add;
        dots--;
    }
    return f * SND_FPS;
}

static void snd_note(float hz, int l, int dots)
{
    float frames, on;

    frames = snd_frames(l, dots);
    if (hz <= 0)
        on = 0;
    else if (snd_mode == 2)
        on = frames;
    else if (snd_mode == 0)
        on = frames * 0.75;
    else
        on = frames * 0.875;
    snd_add(hz, frames, on);
}

/* Run a PLAY string. Returns 0, or 1 for a command that is not understood. */
static int snd_play(char *s)
{
    int i = 0, c, n, l, dots, semi, bad = 0;

    snd_setup();
    while (s[i] != '\0' && !bad) {
        c = s[i];
        i++;
        if (c >= 'a' && c <= 'z')
            c = c - 32;
        if (c == ' ' || c == ';' || c == '\t')
            continue;
        if (c >= 'A' && c <= 'G') {
            semi = c == 'C' ? 0 : c == 'D' ? 2 : c == 'E' ? 4 :
                   c == 'F' ? 5 : c == 'G' ? 7 : c == 'A' ? 9 : 11;
            if (s[i] == '#' || s[i] == '+') {
                semi++;
                i++;
            } else if (s[i] == '-') {
                semi--;
                i++;
            }
            l = snd_num(s, &i);
            if (l < 0)
                l = snd_length;
            else if (l < 1 || l > 64) {
                bad = 1;
                break;
            }
            dots = 0;
            while (s[i] == '.') {
                dots++;
                i++;
            }
            snd_note(snd_hz(snd_octave * 12 + semi), l, dots);
        } else if (c == 'O') {
            n = snd_num(s, &i);
            if (n < 0 || n > 6)
                bad = 1;
            else
                snd_octave = n;
        } else if (c == '<') {
            if (snd_octave > 0)
                snd_octave--;
        } else if (c == '>') {
            if (snd_octave < 6)
                snd_octave++;
        } else if (c == 'L') {
            n = snd_num(s, &i);
            if (n < 1 || n > 64)
                bad = 1;
            else
                snd_length = n;
        } else if (c == 'T') {
            n = snd_num(s, &i);
            if (n < 32 || n > 255)
                bad = 1;
            else
                snd_tempo = n;
        } else if (c == 'P') {
            l = snd_num(s, &i);
            if (l < 1 || l > 64) {
                bad = 1;
                break;
            }
            dots = 0;
            while (s[i] == '.') {
                dots++;
                i++;
            }
            snd_note(0, l, dots);
        } else if (c == 'N') {
            n = snd_num(s, &i);
            if (n < 0 || n > 84) {
                bad = 1;
                break;
            }
            dots = 0;
            while (s[i] == '.') {
                dots++;
                i++;
            }
            snd_note(n == 0 ? 0 : snd_hz(n - 1), snd_length, dots);
        } else if (c == 'M') {
            c = s[i];
            i++;
            if (c >= 'a' && c <= 'z')
                c = c - 32;
            if (c == 'N')
                snd_mode = 1;
            else if (c == 'L')
                snd_mode = 2;
            else if (c == 'S')
                snd_mode = 0;
            else if (c == 'F')
                snd_fg = 1;
            else if (c == 'B')
                snd_fg = 0;
            else
                bad = 1;
        } else
            bad = 1;
    }
    if (snd_fg)
        snd_wait();
    return bad;
}

/* SOUND: freq in Hz, ticks of 1/18.2 s. Waits until it has played. */
static void snd_tone(float hz, float ticks)
{
    float frames;

    snd_setup();
    frames = ticks / 18.2 * SND_FPS;
    if (frames < 1)
        return;
    snd_add(hz, frames, frames);
    snd_wait();
}
