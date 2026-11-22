#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// bios.h - the BIOS object: everything V32BIOS remembers
//
// A BIOS has no safe globals (the compiler puts globals at the bottom of RAM, which the
// memory test overwrites; see README), so all state lives in one object, a local of
// main() on the stack at the top of RAM.
//
// The parts of the BIOS are methods of this object, each in its own source file:
//
//   post.c     POST: the power-on screen, the memory test, the device list
//   setup.c    the SETUP utility
//   boot.c     the boot menu, the boot devices, handing over to the cartridge
//
////////////////////////////////////////////////////////////////////////////////////////

// the stages of POST
#define  POST_PHASE_LOGO         0     // the logo and the header, alone for a moment
#define  POST_PHASE_MEMORY       1     // the memory test
#define  POST_PHASE_DEVICES      2     // the device list
#define  POST_PHASE_DONE         3     // finished: the beep and the boot delay
#define  POST_PHASE_ERROR        4     // something failed: waiting for a key

// why the memory test did not run to the end
#define  PN_NONE                 0
#define  PN_SKIPPED              1     // the user pressed ESC
#define  PN_DISABLED             2     // SETUP says no test
#define  PN_WARM                 3     // restart after SETUP

#define  POST_DEVICE_LINES       7

typedef struct Bios
{
        Settings   settings;       // the settings in force
        Input      input;
        Sound      sound;
        Hardware   hardware;
        Clock      clock;
        MemTest    memtest;
        HostDev    host;           // the v32dev mailbox (hostdev.c)

        int        warm;           // this is a restart after SETUP: no memory test, no pauses

        // what POST is showing
        int        p_phase;        // POST_PHASE_*
        int        p_lines;        // lines of the device list shown so far
        int        p_errors;       // problems POST has found
        int        p_want;         // POST_BOOT, POST_SETUP or POST_BOOTMENU: what the user asked for
        int        p_wanted;       // ... and whether they did ask
        int        p_countdown;    // frames of boot delay left
        int        p_note;         // PN_*: why the memory test did not run to the end
        int        p_spin_next;    // the device spun up next: 0 the memory card, 1..4 the v32dev channels, 5 all done
        int        p_spin_active;  // the device spinning up now (same numbers), or -1
        int        p_spin_until;   // the frame its spin-up ends
        int        p_spin_waited;  // the host was given a moment to bring its disks up (device 5 is that wait)
        int        b_device;       // the DEV_* being booted: BOOTINFO word 1 (boot.c, docs/BOOT.md)
        int        b_result[NUM_DEVICES];   // BOOT_* of each device tried in the latest boot attempt

        // post.c

        // boot.c
}
Bios;

void bios_init (Bios *self);
int bios_post (Bios *self);  // POST_BOOT, POST_SETUP or POST_BOOTMENU
int bios_setup (Bios *self);  // returns when SETUP is left
int bios_boot_menu (Bios *self);  // a DEV_* to boot, DEV_NONE for "use the usual order", -1 for SETUP
int bios_boot (Bios *self, int device);  // tries `device` and then the settings' order; returns (1: SETUP wanted) only if nothing boots
void bios_new_frame (Bios *self);  // start of a frame: ui_begin and poll
void bios_hardware_error_screen (Bios *self);

// post.c
void bios_post_draw (Bios *self);
void bios_post_memory_line (Bios *self, int row);
void bios_post_device_lines (Bios *self, int row);

// boot.c
int bios_boot_try (Bios *self, int device);
void bios_boot_handoff (Bios *self, int entry, int hint);  // the address to start at; hint: BOOT_HINT_DISK or 0
int  bios_has_volume (int *sector);
int bios_boot_card (Bios *self);  // the memory card's boot image: BOOT_*, or does not return
int bios_boot_host (Bios *self);  // a host disk's boot image: BOOT_*, or does not return
int bios_boot_image (Bios *self, int *sector, int *payload, int avail, int limit);  // an image: header, payload (in RAM or on the card)
int *bios_boot_area (int *sector, int total);   // the table entry of the first boot image area of a boot sector, or 0
int bios_boot_failure (Bios *self);  // nothing booted; 1 if SETUP was asked for

