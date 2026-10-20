# Sound

A Vircon32 BIOS has exactly one sound. `assets/BiosSound.wav` is the stock BIOS sound, **bit for bit**
(samples 0-105727, the startup chime), with three short "cells" appended; the BIOS plays a cell by assigning
the sound to a channel and setting the channel position. `tools/mksound.py` builds the wav and writes
`inc/sounds.hpp` with the offsets (output is deterministic; the stock sound is `assets/BiosSound.stock.wav`).

| cell | start | length | what |
|------|------:|-------:|------|
| TICK | 106000 | 735 (one frame) | one click, then silence; looped (the sound's loop points are set to this cell) it is a 60 Hz click train. Channel speed 0.5 gives a slow tick, 3.0 a buzz: the memory test's sound |
| BEEP | 107000 | 22050 | 1 kHz, 160 ms, then silence: the POST beep |
| ERROR | 129100 | 30869 | 400 Hz, 450 ms, then silence: memory failure |

Rules observed (`src/sound.cpp`): `play` resets the position and loop, so those are set after it; a sound is
assigned only to a stopped channel; loop points belong to the sound (restored by `Sound::reset`); channel speed
persists, so `reset` returns channels 0-1 to speed 1.0, no loop, and the global volume to 1.0 before the
cartridge starts. The memory test's speed follows the count: `0.5 + 2.5 * kW / 4096`.
