# 23. Games: the screen, the pads and the frame

**Readers:** programmers who have written a first program in BASIC ([chapter 16](16-basic-a-first-program.md)), in assembly ([chapter 19](19-asm-your-first-command.md)) or in C ([chapter 22](22-cc-compiling-c-on-the-console.md)). This chapter gives a program the whole screen, the gamepads and a few beeps, the same way in all three languages. The next three chapters use it to build Pong, Snake and a scrolling shooter, each written three times.

A command such as `DIR` prints lines and ends. A game is different: it owns the screen, it reads the controller sixty times a second, and it runs until the player says stop. Since version 20 of the system API (V32DOS `20261213-dev`), the system has calls for exactly that. A BASIC program gets the same things as statements.

## Contents

- [What a game needs](#what-a-game-needs)
- [The frame loop](#the-frame-loop)
- [Taking the screen and giving it back](#taking-the-screen-and-giving-it-back)
- [Drawing: rectangles and text](#drawing-rectangles-and-text)
- [The gamepads, and the keyboard as a gamepad](#the-gamepads-and-the-keyboard-as-a-gamepad)
- [Sound, time and random numbers](#sound-time-and-random-numbers)
- [One program, three languages: MOVE](#one-program-three-languages-move)
- [BASIC's game statements](#basics-game-statements)
- [Playing a game without a player: v32sim](#playing-a-game-without-a-player-v32sim)
- [The rules the next three chapters follow](#the-rules-the-next-three-chapters-follow)
- [Try it](#try-it)

## What a game needs

| Need | ASM and C (`os->...`) | BASIC |
|---|---|---|
| the whole screen | `gfx_begin()`, then `gfx_end()` | `SCREEN 9`, then `SCREEN 0` |
| to draw | `gfx_clear(colour)`, `gfx_rect(x, y, w, h, colour)`, `gfx_text(x, y, s, colour, scale)` | `LINE ... BF`, `PSET`, `CIRCLE`, `PRINT` ([chapter 17](17-basic-graphics-and-sound.md)) |
| a steady 60 frames a second | `frame()` | `VSYNC` |
| the controller | `pad(port)`, `pad_frames(port, button)` | `PAD`, `PADPRESSED`, `PADHELD` (and QBasic's `STICK`, `STRIG`) |
| sound | `sound(channel, hz, frames)` | `SOUND`, `BEEP`, `PLAY` |
| time | `ticks()` | `FRAMES`, `TIMER` |
| chance | `rnd(n)` | `RND`, `RANDOMIZE` |
| a way out | `breakhit()` (Ctrl-C) | `VSYNC` stops on Ctrl-C by itself |

The calls are members of the API table ([chapter 21](21-modules-and-the-system-api.md)). In C they are `os->gfx_rect(...)`. In assembly the assembler knows their offsets (`os_gfx_rect`) and the button numbers (`DOS_PAD_A`), as it knows every other member and constant of `dosapi.h`. The reference is the end of `mod/dosapi.h` and the top of `src/game.c` in the source.

## The frame loop

The console draws a new picture 60 times a second. A game is a loop that does one turn per picture, and every game in this series has the same shape:

```c
for (;;) {
    update();           /* read the pad, move things, decide what happened: draws nothing */
    if (quit)
        break;
    draw();             /* draw the picture of this moment */
    os->frame();        /* show it, and wait for the next frame */
}
```

`frame()` is the clock. It shows what was drawn and waits until the console starts its next frame, so a loop with one `frame()` runs exactly 60 times a second, as long as a turn takes less than a sixtieth of a second. A turn that takes longer is not an error: the loop just waits for the frame after, and the game runs at 30 frames a second for that turn.

Keep the two halves apart. **Update** reads the controller and moves things. **Draw** only paints. A pause is then an update that does nothing while the drawing goes on, and a "game over" screen is the same drawing with words on top.

## Taking the screen and giving it back

`gfx_begin()` makes the screen the program's. The text on it is put away, not lost, and the screen turns black. From then on the terminal draws nothing over the game. `gfx_end()` puts the text screen back as it was, with the cursor where it was, so after a game the prompt continues under the command that started it:

```text
MEM:\>move
The box stopped at 384,164 after 1 beeps.
MEM:\>
```

The game ran in between, on a screen of its own. A program that ends, or fails, without calling `gfx_end()` gets the text screen back anyway. Any tone it left sounding is also stopped.

`printf` and `os->puts` still work while the game has the screen, but what they print goes to the hidden text screen, and the game draws over it. Print after `gfx_end()`, as `MOVE` does.

## Drawing: rectangles and text

The screen is 640 pixels wide and 360 high (`DOS_SCREEN_W`, `DOS_SCREEN_H`), with `(0, 0)` at the top left. There are three drawing calls:

- **`gfx_clear(colour)`** fills the whole screen.
- **`gfx_rect(x, y, w, h, colour)`** fills a rectangle `w` pixels wide and `h` high, its top left corner at `(x, y)`. Parts off the screen are cut off.
- **`gfx_text(x, y, string, colour, scale)`** writes a string in the BIOS font, the one the text screen uses. A character is 10 pixels wide and 20 high, times `scale`: `scale` 3 gives 30 x 60 letters for a title. A `\n` in the string starts a new line under the first character.

A **colour** is either a number from 0 to 15, the 16 colours of the text screen (0 black, 1 blue, 2 green, 4 red, 7 light grey, 14 yellow, 15 white: the quick reference has them all), or any colour at all, made with `DOS_RGB(red, green, blue)`, each part 0 to 255. The two can never be mixed up: an RGB colour has its top byte set, which makes it negative. In assembly, write the RGB colour as one number: `0xFF`, then blue, green and red, so `DOS_RGB(255, 200, 0)` is `0xFF00C8FF`.

There are no sprites and no pictures. The console's GPU draws only rectangles cut from textures, and a program loaded from a card cannot bring textures with it, since those come with a cartridge. Rectangles and text are what is left, and they are enough for the games of the next chapters. A rectangle is drawn as one solid block of the BIOS font, scaled and tinted, the same way BASIC's `LINE ... BF` works.

What is drawn **stays on the screen** until something is drawn over it. A game in ASM or C can therefore choose:

- **Redraw everything every frame**: `gfx_clear`, then all the objects. This is the simplest way. A clear is a single rectangle, so it is cheap. It is how `MOVE.C` and `MOVE.ASM` work.
- **Redraw only what changed**: paint the background colour over where something was, then draw it where it is. This is what BASIC must do, because BASIC's picture also keeps a copy of every pixel in memory, and a full-screen `LINE ... BF` sixty times a second is far too slow for an interpreter.

The GPU can paint 2,073,600 pixels per frame, nine full screens' worth. A draw past that budget is skipped, not delayed, so a frame that asks for too much loses some of its rectangles. The games here stay well inside it.

## The gamepads, and the keyboard as a gamepad

The console has four gamepad ports, 0 to 3. Player 1 is port 0. A gamepad has a d-pad and seven buttons:

| Number | Button | Constant | BASIC name used in this series |
|---|---|---|---|
| 0 | d-pad left | `DOS_PAD_LEFT` | `BLEFT` |
| 1 | d-pad right | `DOS_PAD_RIGHT` | `BRIGHT` |
| 2 | d-pad up | `DOS_PAD_UP` | `BUP` |
| 3 | d-pad down | `DOS_PAD_DOWN` | `BDOWN` |
| 4 | A | `DOS_PAD_A` | `BA` |
| 5 | B | `DOS_PAD_B` | `BB` |
| 6 | X | `DOS_PAD_X` | `BX` |
| 7 | Y | `DOS_PAD_Y` | `BY` |
| 8 | L | `DOS_PAD_L` | `BL` |
| 9 | R | `DOS_PAD_R` | `BR` |
| 10 | START | `DOS_PAD_START` | `BSTART` |

These are the numbers of the [v32basic](https://github.com/wedge1020/v32ref) cartridge BASIC too, so a game written for one reads the same in the other.

There are two questions to ask a pad:

- **`pad(port)`**: which buttons are down now? The answer has one bit per button: bit 0 for left, bit 4 for A, and so on. `p & (1 << DOS_PAD_RIGHT)` is "right is held". It returns **-1** when nothing is connected to the port. Use it for anything continuous: a paddle that moves while the d-pad is held.
- **`pad_frames(port, button)`**: for how many frames has this button been down? 0 while it is up, **1 on the frame it was pressed**, 2 on the next, and so on. `pad_frames(0, DOS_PAD_A) == 1` is "A was just pressed", once per press however long it is held. Use it for anything that should happen once: a shot, a pause, a menu step. `pad_frames(0, DOS_PAD_A) >= 60` is "held for a second".

**The keyboard plays too.** A v32kbd keyboard sits on a gamepad port as well (port 2 unless the `KBD` command moved it: `KBD` alone says where it is). When a program reads the keyboard's port, the keyboard answers as if it were a pad:

| Button | Keys |
|---|---|
| left, right, up, down | the arrow keys, or A, D, W, S |
| A | Space, Z or J |
| B | X or K |
| X | C or U |
| Y | Esc, V or I |
| L, R | Q, E |
| START | Enter or P |

So a game that reads port 0 is played with a gamepad on port 0. If you play with the keyboard, plug it into port 0 and type `KBD 0` (in `AUTOEXEC.BAT` if it stays there), and the same game works from the keys. Several keys can be held at once (up and fire), which typing never needs.

One detail keeps the keys honest. The Enter that starts the program is still down when the program begins, and a game that waits for START must not take that Enter as a press. So any key that is already down when a program starts counts as up until it is released and pressed again.

## Sound, time and random numbers

**`sound(channel, hz, frames)`** plays a tone of `hz` (20 to many thousands) on channel 0 to 3, for `frames` frames. `frames` 0 means "until stopped", and `hz` 0 stops the channel. Four channels can sound at once: a bounce on one, music on another. Changing the pitch of a channel that is already sounding does not restart it, so a tone can slide (`sound(1, 800 - 40 * i, 2)` each frame makes a falling "pew"). The console's sound chip plays only stored sounds, so every tone is the square wave that the cartridge carries, played faster or slower. It is the same sound as BASIC's `SOUND` and `PLAY`.

**`ticks()`** counts frames since the console was switched on, 60 a second. Time in a game is counted in frames: a timer is a number that goes down by one every turn of the loop.

**`rnd(n)`** is a random number from 0 to `n - 1`, from the console's own generator. It needs no seed and gives a different game every time. In BASIC, use `RANDOMIZE FRAMES` once and then `RND`.

## One program, three languages: MOVE

`MOVE` is the smallest program with every part of a game: a yellow box that the d-pad moves, a beep and a counter for A, and Y to go back to DOS. The three versions are in `tutorial/examples/ch23-games` of the source. Put them on your card with `v32mem insert` ([chapter 2](02-getting-it-running.md)), or type one in with `EDIT`.

**C.** It is the easiest to read, so it comes first:

```c
static void update(void)
{
    int p = os->pad(0);

    if (p < 0)                          /* no gamepad (or keyboard) on port 0 */
        return;
    if (p & (1 << DOS_PAD_LEFT))  bx -= SPEED;
    if (p & (1 << DOS_PAD_RIGHT)) bx += SPEED;
    if (p & (1 << DOS_PAD_UP))    by -= SPEED;
    if (p & (1 << DOS_PAD_DOWN))  by += SPEED;
    /* ... keep it on the screen ... */
    if (os->pad_frames(0, DOS_PAD_A) == 1) {   /* just pressed: once per press */
        os->sound(0, 880, 6);
        beeps++;
    }
}

static void draw(void)
{
    char line[40];

    os->gfx_clear(1);                           /* blue: colours 0..15 are the text screen's */
    os->gfx_rect(0, 0, DOS_SCREEN_W, 32, 0);
    sprintf(line, "BEEPS %d", beeps);
    os->gfx_text(8, 6, line, 15, 1);
    os->gfx_text(400, 6, "Y: BACK TO DOS", 7, 1);
    os->gfx_rect(bx, by, SIZE, SIZE, DOS_RGB(255, 200, 0));
}

void main(void)
{
    os->gfx_begin();
    for (;;) {
        update();
        if (os->pad_frames(0, DOS_PAD_Y) == 1 || os->breakhit())
            break;
        draw();
        os->frame();                            /* show it, wait for the next frame */
    }
    os->gfx_end();
    printf("The box stopped at %d,%d after %d beeps.\n", bx, by, beeps);
}
```

```text
MEM:\>cc move.c
2221 words, 178 code and 43 data relocations -> _CCTMP.COM
MOVE.COM written
MEM:\>move
The box stopped at 384,164 after 1 beeps.
```

![a blue screen with a black bar at the top reading BEEPS 1 and Y: BACK TO DOS, and a yellow square right of centre](img/move-c.png)

**Assembly.** `MOVE.ASM` is the same program in 444 words instead of 2,221. It is longer to read, because every call is written out. One call, `os->pad_frames(0, DOS_PAD_A) == 1`, looks like this:

```asm
    mov  R2, 0                  ; os->pad_frames(0, DOS_PAD_A) == 1: A was just pressed
    mov  [SP], R2
    mov  R2, DOS_PAD_A
    mov  [SP+1], R2
    mov  R1, [_os]
    iadd R1, os_pad_frames
    mov  R1, [R1]
    call R1
    ieq  R0, 1
    jf   R0, _moved
```

That is the pattern of [chapter 19](19-asm-your-first-command.md): the arguments go at `[SP]`, `[SP+1]` and on, and the table's member is loaded and called. `MOVE` reserves five argument words once, at the start, because `gfx_rect` and `gfx_text` take five. Testing a bit of `pad`'s answer is an `and`: right is bit 1, value 2:

```asm
    mov  R2, [_p]               ; right: bit 1, value 2
    and  R2, 2
    jf   R2, _noright
    mov  R3, [_bx]
    iadd R3, 4
    mov  [_bx], R3
_noright:
```

Assembly has no `printf`, so the counter on the screen comes from a small routine, `_itoa`. It divides by ten and writes the digits backwards from the end of a buffer. The games of the next chapters use it for their scores:

```asm
_itoa:
    mov  R1, _digits
    iadd R1, 11                 ; the terminating 0 is already there
_itoa_next:
    isub R1, 1
    mov  R2, R0
    imod R2, 10
    iadd R2, '0'
    mov  [R1], R2
    idiv R0, 10
    mov  R2, R0
    igt  R2, 0
    jt   R2, _itoa_next
    mov  R0, R1
    ret
```

```text
MEM:\>asm move.asm
444 words, 45 code and 17 data relocations -> move.COM
MEM:\>move
The box stopped after 1 beeps.
```

**BASIC.** It is the shortest, and the only one that does not redraw the whole screen. It paints the old box blue before drawing the new one:

```basic
CONST BLEFT = 0, BRIGHT = 1, BUP = 2, BDOWN = 3, BA = 4, BY = 7
CONST SIZE = 32, SPEED = 4
SCREEN 9
LINE (0, 0)-(639, 349), 1, BF
px = 304: py = 164: beeps = 0
DO
  qx = px: qy = py
  px = px + SPEED * (PAD(BLEFT) - PAD(BRIGHT))
  py = py + SPEED * (PAD(BUP) - PAD(BDOWN))
  IF px < 0 THEN px = 0
  IF px > 639 - SIZE THEN px = 639 - SIZE
  IF py < 40 THEN py = 40
  IF py > 349 - SIZE THEN py = 349 - SIZE
  IF PADPRESSED(BA) THEN SOUND 880, 2: beeps = beeps + 1
  IF px <> qx OR py <> qy THEN LINE (qx, qy)-(qx + SIZE - 1, qy + SIZE - 1), 1, BF
  LINE (px, py)-(px + SIZE - 1, py + SIZE - 1), 14, BF
  LOCATE 1, 1: PRINT "BEEPS"; beeps
  VSYNC
LOOP UNTIL PADPRESSED(BY)
SCREEN 0
PRINT "The box stopped at " + LTRIM$(STR$(px)) + "," + LTRIM$(STR$(py)) + " after " + LTRIM$(STR$(beeps)) + " beeps."
```

`PAD` is -1 while a button is held, so `PAD(BLEFT) - PAD(BRIGHT)` is +1 when right is held, -1 for left, and 0 for both or neither. One line moves the box both ways. The signs look backwards at first: right held makes `PAD(BRIGHT)` -1, and `0 - (-1)` is +1.

![the same box on the BASIC picture, the counter in the top left corner](img/move-bas.png)

Two traps show up here. BASIC does not tell capitals from small letters, so the button constant `BY` and a variable `by` are the **same name**. The program calls its position `px` and `py` for that reason, and `CONST BY = 7` beside a `by` stops with `Duplicate definition`. And V32BASIC's `PRINT` writes a number with a space in front but none after, so `PRINT "after"; 1; "beeps"` comes out as `after 1beeps`. The last line uses `LTRIM$(STR$(n))` to lay the text out exactly as the C version does.

| | Source | Built | Speed |
|---|---|---|---|
| `MOVE.BAS` | 927 bytes | (interpreted by `BASIC.COM`) | 60 frames a second, redrawing only the box |
| `MOVE.ASM` | 6,491 bytes | `MOVE.COM`, 444 words | 60 frames a second, a tiny part of each |
| `MOVE.C` | 1,749 bytes | `MOVE.COM`, 2,221 words | 60 frames a second |

## BASIC's game statements

These were added with the game calls. The full reference is in [docs/V32BASIC.md](../docs/V32BASIC.md):

| Statement or function | Does |
|---|---|
| `VSYNC` | shows the frame and waits for the next one: the end of a game loop. Ctrl-C stops the program here with `Break`. |
| `FRAMES` | frames since power on, 60 a second. Use it for timers, blinking (`IF (FRAMES \ 30) MOD 2 = 0`) and `RANDOMIZE FRAMES`. |
| `PAD(b[, port])` | -1 while button `b` is held, else 0. The port is 0 unless given. |
| `PADPRESSED(b[, port])` | -1 only on the frame `b` went down |
| `PADHELD(b[, port])` | frames `b` has been held, 0 while it is up |
| `STICK(n)` | QBasic's joystick: `n` 0 and 1 are x and y of pad 0, 2 and 3 of pad 1. The answer is 1, 100 or 200 (low, centre, high), so an old QBasic game that reads a joystick runs on the d-pad. |
| `STRIG(n)` | QBasic's triggers: `STRIG(1)` is -1 while A of pad 0 is down, and `STRIG(0)` is -1 if A was pressed since the last `STRIG(0)`. 2 and 3 are the same for pad 1, 4 to 7 the same with B. |

A BASIC game is slower than the other two by a long way. The interpreter reads each line's text every time it runs it, about a thousand simple lines a second ([chapter 17](17-basic-graphics-and-sound.md#speed)), which is about 20 lines per frame at 60 frames a second. A game that needs more than that per turn either gets fewer frames a second or does less per frame. The next chapters show both choices.

## Playing a game without a player: v32sim

A game waits for a player, so testing one needs a player that the computer provides. `tests/examples.sh` in the source plays every example of these chapters in v32sim ([chapter 32](32-testing-and-debugging-with-v32sim.md)). It puts the example's files on a fresh card, boots V32DOS, and feeds v32sim a script of commands: type a command, let frames pass, press a button, take a screenshot. Here is the one for `MOVE.C`:

```text
# dir: tutorial/examples/ch23-games
kbd type "cc move.c\n"
continue
run 6
console
kbd type "move\n"
run 200
gamepad 0 right
run 20
gamepad 0 right
gamepad 0 A
run 3
gamepad 0 A
run 10
screenshot obj/examples/ch23-move-c.png
gamepad 0 Y
continue
run 6
console
```

`gamepad 0 right` presses right, and the second one releases it. In between, 20 frames pass, and the box moves 20 times 4 pixels, from 304 to 384. A file of expected lines (`The box stopped at 384,164 after 1 beeps.`) must then appear on the text screen:

```text
$ sh tests/examples.sh ch23-move-bas ch23-move-c ch23-move-asm
pass ch23-move-bas
pass ch23-move-c
pass ch23-move-asm
```

The screenshots in this chapter and the next three were taken by these scripts.

## The rules the next three chapters follow

Pong, Snake and the shooter are each written three times, in BASIC, assembly and C, as the same game with the same rules. So that one way of playing works for all of them:

- player 1 is pad 0 (or the keyboard on port 0);
- each starts on a title screen, and **START** plays;
- START pauses during play;
- after a game over, the game goes back to the title;
- **Y** (Esc on the keyboard), on the title or during play, goes back to DOS, and so does Ctrl-C;
- each prints one line when it ends, the same in every language: the score.

## Try it

1. **Everyone.** Build and run all three versions of `MOVE`. Do they move at the same speed? Hold right for a second and count the steps.
2. **Programmers (C).** Make B change the box's colour: keep a colour number, `pad_frames(0, DOS_PAD_B) == 1` adds one, and draw with it (wrap 15 back to 1, skipping the blue of the background).
3. **Programmers (C or ASM).** Give the box a speed that grows while a direction is held: `pad_frames(0, DOS_PAD_RIGHT) / 10 + 1` pixels a frame. What does holding for two seconds do?
4. **Programmers (BASIC).** Add a second box for pad 1 (`PAD(BLEFT, 1)` ...). With the keyboard on port 1 (`KBD 1`), two people can play.
5. **Programmers (ASM).** Make A play a rising tone: on each frame that A is held, call `sound(0, 400 + 20 * frames, 2)`, with `frames` from `pad_frames`.
6. **Advanced.** Write a test script for your version of exercise 2 that presses B three times and checks the colour in a screenshot.

---

← [22. CC: compiling C on the console](22-cc-compiling-c-on-the-console.md) · [Index](README.md) · [24. Tutorial: Pong](24-tutorial-pong.md) →
