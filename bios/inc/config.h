#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// config.h - build-time settings for V32BIOS
//
// Everything in here is a plain pre-processor value. The values the user can change
// from the SETUP screen (and their defaults) are in settings.h, not here.
//
////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////
//
// identification, as shown on the POST screen and in SETUP
//
#define  BIOS_NAME               "V32BIOS"
#define  BIOS_VERSION            "1.02"
#define  BIOS_DATE               "2026.11.03"
#define  BIOS_ID_STRING          "2026.11.03-V32-BIOS-1.02-0"
#define  BIOS_COPYRIGHT          "Copyright (C) 2026 V32BIOS project"

////////////////////////////////////////////////////////////////////////////////////////
//
// the keyboard: a v32io keyboard (v32kbd device or hardware adaptor) on this gamepad
// port (0-3) unless SETUP says otherwise. Same convention as debuggerBIOS-ng and
// v32DOS: the third port, "Gamepad 3".
//
#define  KEYBOARD_PORT_DEFAULT   2

////////////////////////////////////////////////////////////////////////////////////////
//
// keys repeat while held (the v32kbd device sends one press and one release, nothing
// in between, so the BIOS makes its own repeat): after this many frames, then every
// so many frames. SETUP's "Key Repeat Rate" picks one of the rates.
//
#define  REPEAT_DELAY            20
#define  REPEAT_RATE_SLOW        6
#define  REPEAT_RATE_NORMAL      3
#define  REPEAT_RATE_FAST        1

////////////////////////////////////////////////////////////////////////////////////////
//
// the memory test (see memtest.c)
//
//   MEMTEST_BLOCK        words per block (a power of two; the test's two pattern buffers
//                        are this big and live on the BIOS stack)
//   MEMTEST_FRAME_BUDGET 225000
//   MEMTEST_QUICK_BLOCKS blocks per frame of the QUICK test, which would otherwise be
//                        over before anyone could see it (block operations take one
//                        cycle however long the block is)
//
#define  MEMTEST_BLOCK           1024
#define  MEMTEST_FRAME_BUDGET 225000
#define  MEMTEST_QUICK_BLOCKS    64

// the memory test's tick: a steady click train that does not change with the count.
//   MEMTEST_TICK_SPEED   channel speed of the 60 Hz click cell (0.5 = 30 clicks a second)
//   MEMTEST_TICK_VOLUME  channel volume (1.0 was the old level; 0.5 is half of it)
#define  MEMTEST_TICK_SPEED      0.5
#define  MEMTEST_TICK_VOLUME     0.5

// The hard drive sounds (sound.c): the channel volume, and the frames of quiet that make an access a new
// seek (rather than a click, or nothing).
#define  HDD_VOLUME              0.55
#define  HDD_SEEK_GAP            7
#define  HDD_CLICK_GAP           2

// words kept out of the destructive test: the BIOS's own working storage. The bottom
// window holds compiler globals, the top window the stack and the BIOS object. They
// are tested word by word WITHOUT destroying them instead (see memtest.c).
#define  MEMTEST_LOW_RESERVED    1024
#define  MEMTEST_HIGH_RESERVED   4096

// build with  -DMEMTEST_FAULT_AT=0x00012345  to pretend that word is bad, which
// exercises the failure screen (tests/scripts/memfail)
// #define MEMTEST_FAULT_AT      0x00012345

////////////////////////////////////////////////////////////////////////////////////////
//
// POST pacing, in frames (60 per second)
//
#define  POST_LOGO_FRAMES        24    // logo and header alone, before anything is tested
#define  POST_LINE_FRAMES        14    // between the lines of the device list
#define  POST_DONE_FRAMES        10    // after the last line, before the beep
#define  POST_HOST_WAIT          45    // frames the v32dev line waits for a host that has not brought a disk up yet
#define  POST_FLASH_FRAMES       30    // blink period of the key hints
