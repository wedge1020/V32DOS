# Sound

A Vircon32 BIOS has exactly one sound. `assets/BiosSound.wav` is the stock BIOS sound, **bit for bit**
(samples 0-105727, the startup chime), with a few short "cells" appended; the BIOS plays a cell by assigning
the sound to a channel and setting the channel position. `tools/mksound.py` builds the wav and writes
`inc/sounds.h` with the offsets (output is deterministic; the stock sound is `assets/BiosSound.stock.wav`).

| cell | start | length | what |
|------|------:|-------:|------|
| TICK | 106000 | 735 (one frame) | one click, then silence; looped (the sound's loop points are set to this cell) it is a 60 Hz click train. Channel speed 0.5 gives a steady 30 Hz tick, which is the memory test's sound (played at half volume) |
| BEEP | 107000 | 22050 | 1 kHz, 160 ms, then silence: the POST beep |
| ERROR | 129100 | 30869 | 400 Hz, 450 ms, then silence: memory failure |
| TONE | 160000 | 1312 | V32DOS's voice: a square wave (+-9000), 32 samples to the cycle, 40 looped cycles (loop end = start + 1279) and one of padding. Played at speed f / 1378.125 it sounds f Hz. V32DOS finds start and loop end in words 4 and 5 of the ROM volume's header, so BASIC's PLAY/SOUND/BEEP work when it runs from the BIOS with no cartridge |

| HDD | 165000 | 59000 | the hard drive (`tools/mkhdd.py` of the V32DOS tree makes it; the cartridge plays the same cells from its own `assets/hdd.wav`). Cells inside it, from its start: **UP** (0, 48000) a motor spinning up with a bearing whine and two calibration clicks, played at power on by POST; **SEEK** (50000, 6000) a rattle of head steps; **CLICK** (57000, 1500) one step. Played on channel 2 (`CHANNEL_HDD`) as one-shots; `sound_hdd_access` is called when the BIOS reads the card for a boot image, a host disk, or saves the settings, and never blocks. A SEEK starts after `HDD_SEEK_GAP` (7) frames of quiet, a CLICK after `HDD_CLICK_GAP` (2), and not while the spin-up plays. At POST (unless quick, warm or DEL/F8 was pressed) the device list is serialized: when the memory card's line appears the card spins up and the list waits for the UP cell to finish (the line says *spinning up ...*), and when the v32dev line appears each ready host disk does the same in channel order (*Disk N spinning up ...*; a live mailbox with no disk up yet gets `POST_HOST_WAIT` frames, *waiting for the host ...*). With a quick POST there is one spin-up for the lot. SETUP: *Hard Drive Sounds* (setting 17). The start is word 6 of the ROM volume's header, and bit 30 of the word left at RAM[0x003FFFFF] (`BOOT_HINT_NOHDD`) says the setting is off, so V32DOS run from the BIOS follows it |

Rules observed (`src/sound.c`): `play` resets the position and loop, so those are set after it; a sound is
assigned only to a stopped channel; loop points belong to the sound (restored by `Sound::reset`); channel speed
persists, so `reset` returns channels 0-1 to speed 1.0, no loop, and the global volume to 1.0 before the
cartridge starts. The memory test's tick is steady: `MEMTEST_TICK_SPEED` (0.5) and `MEMTEST_TICK_VOLUME` (0.5) in `inc/config.h`; it no longer speeds up with the count.
