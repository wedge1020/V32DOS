#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// bios.hpp - the BIOS object: everything V32BIOS remembers
//
// A BIOS has no safe globals (the compiler puts globals at the bottom of RAM, which the
// memory test overwrites; see README), so all state lives in one object, a local of
// main() on the stack at the top of RAM.
//
// The parts of the BIOS are methods of this object, each in its own source file:
//
//   post.cpp     POST: the power-on screen, the memory test, the device list
//   setup.cpp    the SETUP utility
//   boot.cpp     the boot menu, the boot devices, handing over to the cartridge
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

#define  POST_DEVICE_LINES       6

class Bios
{
    public:
        Settings   settings;       // the settings in force
        Input      input;
        Sound      sound;
        Hardware   hardware;
        Clock      clock;
        MemTest    memtest;

        int        warm;           // this is a restart after SETUP: no memory test, no pauses

        // what POST is showing
        int        p_phase;        // POST_PHASE_*
        int        p_lines;        // lines of the device list shown so far
        int        p_errors;       // problems POST has found
        int        p_want;         // POST_BOOT, POST_SETUP or POST_BOOTMENU: what the user asked for
        int        p_wanted;       // ... and whether they did ask
        int        p_countdown;    // frames of boot delay left
        int        p_note;         // PN_*: why the memory test did not run to the end
        int        b_result[NUM_DEVICES];   // BOOT_* of each device tried in the latest boot attempt

        void  init          (void);
        int   post          (void);             // POST_BOOT, POST_SETUP or POST_BOOTMENU
        int   setup         (void);             // returns when SETUP is left
        int   boot_menu     (void);             // a DEV_* to boot, DEV_NONE for "use the usual order", -1 for SETUP
        int   boot          (int device);       // tries `device` and then the settings' order; returns (1: SETUP wanted) only if nothing boots

        void  new_frame     (void);             // start of a frame: ui_begin and poll
        void  hardware_error_screen (void);

    private:
        // post.cpp
        void  post_draw     (void);
        void  post_memory_line  (int row);
        void  post_device_lines (int row);

        // boot.cpp
        int   boot_try      (int device);
        void  boot_handoff  (int entry);            // the address to start at
        int   boot_card     (void);                 // the memory card's boot image: BOOT_*, or does not return
        int   boot_failure  (void);                 // nothing booted; 1 if SETUP was asked for
};
