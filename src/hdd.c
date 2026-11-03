/* ****************************************************************************
 *  hdd.c -- the hard drive sounds: a spin-up when V32DOS starts, and a rattle of the heads when a
 *  volume on the memory card or on a host disk is read or written.
 *
 *  The sound is a few cells in one sound (tools/mkhdd.py, src/hdd_cells.h): UP, SEEK and CLICK, each
 *  played by starting a channel at the cell's position. The cartridge carries them as its second #sound;
 *  run from V32BIOS the kernel plays the BIOS's own copy, whose place is word 6 of the ROM volume's
 *  header (0 in a BIOS that has none: then there is no sound, and nothing else changes).
 *
 *  Never blocking: a play is a few register writes, and the SPU mixes the channel on its own. A tight
 *  loop of reads does not make a tight loop of sounds: the cells are one-shots and a new one starts
 *  only when the video frame counter has moved on (a SEEK for a gap of a tenth of a second or
 *  more, a CLICK when it is shorter), so a long transfer ratters in step with the screen.
 *
 *  On by default; CONFIG.SYS  HDDSOUND=OFF  (or the BIOS setup, run from the BIOS: bit 30 of the mailbox word) turns it off, and so
 *  does os->hdd_sound(0) for a program. A BASIC program's SOUND/PLAY uses channel 0; this uses 8.
 * ****************************************************************************/

#include "hdd_cells.h"

#define HDD_CHANNEL 8
#define HDD_VOLUME  0.55
#define HDD_SEEK_GAP  7                 /* frames of quiet that make a new access sound like a new seek */
#define HDD_CLICK_GAP 2

static int hdd_enabled = 0;             /* sound now (off while the volumes are first mounted) */
static int hdd_wanted = 1;              /* what CONFIG.SYS and the BIOS setting say */
static int hdd_bios_base;               /* run from the BIOS: the cells' place in its sound, 0 for none */
static int hdd_last = -1000;            /* the frame of the last sound */
static int hdd_up_until;                /* the frame the spin-up ends: the drive is busy until then, accesses are not heard */

static int hdd_frame(void)
{
    asm { "in R0, TIM_FrameCounter" }
}

static int hdd_in_bios(void)
{
    return ((int)&hdd_in_bios & 0xFFF00000) == 0x10000000;
}

/* where the cells are: 1 with the sound's id and base filled in, 0 when there are none to play */
static int hdd_where(int *snd, int *base)
{
    if (hdd_in_bios()) {
        if (hdd_bios_base <= 0)
            return 0;
        *snd = -1;                      /* the BIOS's own sound */
        *base = hdd_bios_base;
        return 1;
    }
    *snd = SND_HDD;
    *base = 0;
    return 1;
}

static void hdd_play(int cell_at)
{
    int snd, base;

    if (!hdd_where(&snd, &base))
        return;
    stop_channel(HDD_CHANNEL);
    assign_channel_sound(HDD_CHANNEL, snd);
    select_channel(HDD_CHANNEL);
    set_channel_volume(HDD_VOLUME);
    play_channel(HDD_CHANNEL);          /* (a play starts at 0: the position and loop go after it) */
    set_channel_position(base + cell_at);
    set_channel_loop(false);
    set_channel_speed(1.0);
}

/* the power on: called once, when the shell is about to start */
static void hdd_power_on(void)
{
    hdd_enabled = hdd_wanted;
    if (!hdd_enabled || hdd_in_bios())      /* (V32BIOS made its own at POST) */
        return;
    hdd_play(HDD_UP_AT);
    hdd_last = hdd_frame();
    hdd_up_until = hdd_last + HDD_UP_LEN / 735;
}

/* a read or a write of n units on a volume that is a disk: the drive makes a noise */
static void hdd_io(int n)
{
    int now, since;

    if (!hdd_enabled || n <= 0)
        return;
    now = hdd_frame();
    since = now - hdd_last;
    if (now - hdd_up_until < 0)
        return;                         /* still spinning up: let it finish */
    if (since >= HDD_SEEK_GAP || since < 0)
        hdd_play(HDD_SEEK_AT);
    else if (since >= HDD_CLICK_GAP)
        hdd_play(HDD_CLICK_AT);
    else
        return;
    hdd_last = now;
}
