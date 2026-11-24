# GORILLA.BAS on V32BASIC: port notes

`examples/GORILLA.BAS` (also on `B:` as `\EXAMPLES\BAS\GORILLA.BAS`) is IBM's QBasic Gorillas (1991) adapted to the V32DOS
BASIC interpreter. Run it with `BASIC GORILLA.BAS`. The language itself is described in [V32BASIC.md](V32BASIC.md).

## What changed from the QBasic source

| QBasic | V32BASIC port |
|---|---|
| `SUB` / `FUNCTION` | `GOSUB` routines (index at the top of the file). Inputs and results are globals with a two-letter prefix (`CtRow`, `DsPlayer`, `PsResult`, ...). |
| `CONST`, `DECLARE`, `TYPE`, `DEF FN`, `DEF SEG`/`PEEK`/`POKE`, `ON ERROR` | Gone. Constants are variables, `FnRan(n)` is `INT(RND * n) + 1`, and `BCoor()` is two arrays. |
| `DATA`/`READ` banana bitmaps | The four sprites are drawn with `PSET` at start-up and saved with `GET`. This does not depend on the EGA bit-plane format. |
| `LINE INPUT`, `SLEEP`, `BEEP`, `CINT`, `LTRIM$` | `INPUT "...", A$`, `Rest`, dropped (invalid key presses are ignored), arithmetic, `MID$(STR$(n), 2)`. |
| CGA path, `Scl()`, `CalcDelay` / `MachSpeed` | Removed. EGA (`SCREEN 9`, 640x350) only. `Rest` waits in real seconds using `TIMER`. |
| `VIEW PRINT` + `CLS 2` | Plain `CLS` (the screen is empty at that point). |

Two tuning knobs are near the top of the file:

- `RestScale!` stretches or removes every pause.
- `ScrWidth` and `ScrHeight` give the screen size. All geometry derives from them.

## Graphics notes that matter for the port

- The GPU cannot read pixels, so a 640x350 attribute copy lives in RAM for `POINT`/`GET`/`PUT`/`PAINT`. Runs of pixels are
  merged into one scaled rectangle.
- Text is a separate layer over the graphics, so `GET` does not capture it. `PRINT`/`LOCATE` work on the 80x24 grid.
- `GET` stores width, height, then one attribute per pixel; the array needs w*h+2 elements.
- `BASIC` shows "Press any key to continue" before leaving a `SCREEN 9` program.
- `Rest` skips waits under 0.04 s, because the interpreter is already slower than that. A banana flight takes a few seconds
  (about 5,000 interpreted lines); building a city is about 20,000.

## How it was tested

The interpreter (`mod/basic.c`) was compiled on a host with a software framebuffer, `PLAY` logging and a scripted keyboard:

- A 60-shot session had 31 explosions, 4 gorilla hits and 4 victory dances, with no BASIC errors.
- Hits by player 1, hits by player 2 and self-hits all score the right player.
- Backspace, a second `.` and values over 360 are handled in the number prompts.
- A two-game session with "play again" ended with every interpreter stack back at 0, using 157 of the 512 variable slots.

On the emulator the intro, prompts, city, sun, gorillas, banana flight, craters and turn changes were checked; the intro tune's
pitches and tempo were checked from rendered audio. Gorilla explosions and the victory dance were only seen in the host build
(a hit depends on the random city).
