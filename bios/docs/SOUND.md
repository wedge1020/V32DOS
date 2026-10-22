# Sound

A Vircon32 BIOS has exactly one sound. `assets/BiosSound.wav` is the stock BIOS sound, **bit for bit**
(samples 0-105727, the startup chime), with three short "cells" appended; the BIOS plays a cell by assigning
the sound to a channel and setting the channel position. `tools/mksound.py` builds the wav and writes
`inc/sounds.hpp` with the offsets (output is deterministic; the stock sound is `assets/BiosSound.stock.wav`).

| cell | start | length | what |
|------|------:|-------:|------|
| TICK | 106000 | 735 (one frame) | one click, then silence; looped (the sound's loop points are set to this cell) it is a 60 Hz click train. Channel speed 0.5 gives a steady 30 Hz tick, which is the memory test's sound (played at half volume) |
| BEEP | 107000 | 22050 | 1 kHz, 160 ms, then silence: the POST beep |
| ERROR | 129100 | 30869 | 400 Hz, 450 ms, then silence: memory failure |
| TONE | 160000 | 1312 | V32DOS's voice: a square wave (+-9000), 32 samples to the cycle, 40 looped cycles (loop end = start + 1279) and one of padding. Played at speed f / 1378.125 it sounds f Hz. V32DOS finds start and loop end in words 4 and 5 of the ROM volume's header, so BASIC's PLAY/SOUND/BEEP work when it runs from the BIOS with no cartridge |

Rules observed (`src/sound.cpp`): `play` resets the position and loop, so those are set after it; a sound is
assigned only to a stopped channel; loop points belong to the sound (restored by `Sound::reset`); channel speed
persists, so `reset` returns channels 0-1 to speed 1.0, no loop, and the global volume to 1.0 before the
cartridge starts. The memory test's tick is steady: `MEMTEST_TICK_SPEED` (0.5) and `MEMTEST_TICK_VOLUME` (0.5) in `inc/config.hpp`; it no longer speeds up with the count.
