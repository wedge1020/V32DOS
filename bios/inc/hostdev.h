#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// hostdev.h - the v32dev mailbox (the last 16384 words of the memory card) and the host
//             disks behind it. The BIOS only reads them: it shows what is there (POST,
//             SETUP) and can boot from a disk (boot.c). Protocol: v32io's
//             docs/v32dev/PROTOCOL.md; V32DOS's mod/v32dev.c is the full driver.
//
// The BIOS has no safe globals, so the state is a part of the Bios object (HostDev) and
// the buffers are a fixed block of RAM, below the stack and above anything a boot image
// may use (HD_SCRATCH): it is cleared again before the hand-over.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  HD_HEADER               0x3003C000     // card word 245760: "DEV1" ...
#define  HD_HOST                 0x3003C040     // the host's parts (written by the host)
#define  HD_CART                 0x3003E020     // ... and ours
#define  HD_MAGIC                0x31564544
#define  HD_CHANNELS             4
#define  HD_PART                 2040
#define  HD_CTRL                 16
#define  HD_RING                 2024
#define  HD_MSGMAX               2020

#define  HD_CLASS_BLOCK          1              // (type >> 24) of a disk
#define  HD_FLAG_RDONLY          1              // descriptor 2
#define  HD_FLAG_BYTES           2

#define  HD_EMU_STILL            3              // calls without an emulator heartbeat: no patch
#define  HD_HOST_STILL           120            // ... without a host heartbeat: the host is gone
#define  HD_TIMEOUT              180            // frames to wait for a reply

// the state of a channel
#define  HD_NONE                 0              // unused, or no live mailbox
#define  HD_NOHOST               1              // the mailbox is live, nobody serves this channel
#define  HD_READY                2

#define  HD_SCRATCH              0x003E0000     // 126976 words of RAM up to BOOT_LOAD_LIMIT: what is read of a disk, then a reply
#define  HD_SCRATCH_WORDS        0x0001F000
#define  HD_REPLY_WORDS          2048           // the reply of one request is staged at the top of it
#define  HD_REPLY                (HD_SCRATCH + HD_SCRATCH_WORDS - HD_REPLY_WORDS)
#define  HD_DATA_WORDS           (HD_SCRATCH_WORDS - HD_REPLY_WORDS)     // what a boot image read from a disk may take

typedef struct HostDev
{
        int   frame;                     // the frame of the last probe
        int   mailbox;                   // the card holds a mailbox header
        int   live;                      // ... and an emulator is keeping it (its heartbeat moves)
        int   beat;
        int   still;
        int   beats;                     // the emulator heartbeat as last seen (for SETUP)
        int   state[HD_CHANNELS];
        int   host_beat[HD_CHANNELS];
        int   host_still[HD_CHANNELS];
        int   type[HD_CHANNELS];
        int   sector_words[HD_CHANNELS];
        int   sectors[HD_CHANNELS];
        int   flags[HD_CHANNELS];
        int   max_sectors[HD_CHANNELS];
        int   session[HD_CHANNELS];      // the host's session when we opened the channel (-1: not opened)
        int   tag;
        int   dirty;                     // the scratch RAM has been used: clear it before a hand-over
        int   abort;                     // ESC was pressed while waiting
        int  *message;                   // what the waiting screen says
}
HostDev;
