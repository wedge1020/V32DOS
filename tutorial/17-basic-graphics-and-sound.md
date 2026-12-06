# 17. BASIC: graphics and sound

**Readers:** programmers and students who have finished [chapter 16](16-basic-a-first-program.md). The pictures in this chapter are real screenshots of the programs printed here, taken from the running system.

V32BASIC draws on the console's screen and plays through its sound chip. This chapter covers the graphics screen, the palette, saving and stamping pictures, reading keys while a program runs, and music.

## Contents

- [Two screens](#two-screens)
- [Shapes](#shapes)
- [Colours and the palette](#colours-and-the-palette)
- [Pictures: GET and PUT](#pictures-get-and-put)
- [Text on top of graphics](#text-on-top-of-graphics)
- [Keys while the program runs: INKEY$](#keys-while-the-program-runs-inkey)
- [Time: TIMER](#time-timer)
- [Sound](#sound)
- [Speed](#speed)
- [Try it](#try-it)

## Two screens

`SCREEN 0` is the text screen (the default): 80 columns by 24 rows. `SCREEN 9` is a picture 640 pixels wide and 350 high, in 16 colours chosen from a palette of 64. Any other mode number is an error. Both clear the screen when you enter them. When a program that ends on `SCREEN 9` finishes, its picture stays up and the system shows `Press any key to continue` before the prompt, as QBasic does.

Coordinates count from the top left, `(0, 0)`, with `x` to the right and `y` down. Anything outside the screen is clipped (not an error).

## Shapes

```basic
10 REM Shapes on the EGA screen
20 SCREEN 9
30 LINE (0, 0)-(639, 349), 1, B
40 LINE (20, 20)-(220, 120), 4, BF
50 CIRCLE (400, 100), 70, 14
60 PAINT (400, 100), 14
70 CIRCLE (320, 250), 60, 10, , , 0.4
80 FOR I = 0 TO 15
90   LINE (20 + I * 38, 300)-(50 + I * 38, 335), I, BF
100 NEXT I
110 LOCATE 3, 30: PRINT "SCREEN 9: 640 x 350"
120 FOR X = 0 TO 639 STEP 4
130   PSET (X, 175 + 40 * SIN(X / 40)), 15
140 NEXT X
```

![the result of DRAW.BAS: a blue frame, a red rectangle, a yellow disc, a green ellipse, sixteen colour boxes, a dotted sine wave and a line of text](img/basic-draw.png)

| statement | draws |
|---|---|
| `PSET (x, y), c` | one pixel in colour `c` |
| `LINE (x1, y1)-(x2, y2), c` | a line; add `, B` for the outline of a box and `, BF` for a filled one |
| `CIRCLE (x, y), r, c` | a circle; more arguments give arcs (angles in radians, counter-clockwise from 3 o'clock) and a squashed `aspect`, as the green ellipse above |
| `PAINT (x, y), c` | fills the area around a point, spreading until it meets a pixel of the **border** colour |
| `POINT(x, y)` | the colour at a pixel (-1 off the screen) |

An argument can be left empty to skip it: `CIRCLE (320, 250), 60, 10, , , 0.4` skips the start and end angles and gives the aspect.

Two things to know about `PAINT`. The border defaults to the paint colour (as in QBasic), so draw the outline in the colour you fill with; the disc above is a circle drawn in 14 and filled with 14. A fill of an area that is too intricate stops with `PAINT area too complex`; paint simple shapes, or break one into several.

## Colours and the palette

A colour is an **attribute**, a number 0 to 15. The palette says which of the 64 EGA colours each attribute shows:

| attribute | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|---|
| colour | black | blue | green | cyan | red | magenta | brown | grey |

and 8 to 15 are the bright versions (dark grey, light blue, light green, light cyan, light red, light magenta, yellow, white). `COLOR fg, bg` picks the text colours with the same numbers.

`PALETTE attribute, ega` changes what an attribute looks like, **everything drawn in it at once**. That is a cheap animation: draw once, then cycle the palette. `PALETTE` with no arguments puts the defaults back. Changing attribute 0 changes the background. An EGA colour is six bits, two per channel, which is why the 64 colours are the same two-bits-a-gun mixes the screenshots show.

## Pictures: GET and PUT

`GET` saves a rectangle of the screen into an array and `PUT` stamps it anywhere. The array holds the width, the height, and then one element per pixel, so it needs **width × height + 2** elements:

```basic
10 REM GET and PUT: draw a face once, stamp it many times
20 SCREEN 9
30 DIM FACE(0 TO 1601)
40 CIRCLE (30, 30), 18, 14
50 PAINT (30, 30), 14
60 PSET (24, 24), 0: PSET (36, 24), 0
70 LINE (22, 36)-(38, 36), 4
80 GET (10, 10)-(49, 49), FACE
90 LINE (0, 0)-(639, 349), 0, BF
100 FOR I = 0 TO 7
110   PUT (40 + I * 70, 40 + I * 30), FACE, PSET
120 NEXT I
130 PALETTE 14, 58
140 LOCATE 2, 2: PRINT "PALETTE 14, 58 turned every yellow face green"
```

![eight small faces in a diagonal line, all light green](img/basic-sprite.png)

The rectangle is 40 × 40, which needs 1,602 elements. Had `DIM FACE(0 TO 402)` been written (enough for 20 × 20), it ends with the error:

```text
BASIC error: GET array too small in line 80
```

The last action of `PUT` says how the picture meets what is there: `PSET` overwrites everything, including the background pixels; `OR`, `AND` and `XOR` combine; and `XOR`, the default, stamps and un-stamps by drawing twice, which is the old way to move a sprite without redrawing the background.

The last line of the program is the palette trick: the faces were drawn in attribute 14 (yellow), and `PALETTE 14, 58` turned every one of them green in one statement.

(In QBasic the array holds a packed bit-plane format. Here it holds one attribute per element, so do not copy QBasic code that reaches into it.)

## Text on top of graphics

On the graphics screen the text is a **separate layer** over the pixels. `PRINT` and `LOCATE` use the 80 × 24 grid and put text on top of whatever is drawn; `GET` does not capture text, `PUT` does not erase it, and the text cell has its own flat background colour (look at the title in the shapes picture, where it cuts a black box out of the yellow disc). Text is wiped off the graphics screen only by `CLS`. Use text for labels and status lines, and draw the moving things yourself.

## Keys while the program runs: INKEY$

`INKEY$` returns the next key pressed, or an empty string if there is none, without waiting:

```basic
10 REM Move a block with W A S D; Q quits
20 SCREEN 9
30 X = 300: Y = 160
40 LOCATE 1, 1: PRINT "W A S D move the block, Q quits"
50 LINE (X, Y)-(X + 19, Y + 19), 12, BF
60 DO
70   K$ = INKEY$
80   IF K$ <> "" THEN
90     LINE (X, Y)-(X + 19, Y + 19), 0, BF
100    SELECT CASE UCASE$(K$)
110    CASE "A"
120      X = X - 20
130    CASE "D"
140      X = X + 20
150    CASE "W"
160      Y = Y - 20
170    CASE "S"
180      Y = Y + 20
190    END SELECT
200    LINE (X, Y)-(X + 19, Y + 19), 12, BF
210  END IF
220 LOOP UNTIL UCASE$(K$) = "Q"
```

![a red square near the middle of the screen, after two D, two S and one W key presses](img/basic-keys.png)

The picture is the screen after `D D S S W` were pressed: two steps right, two down, one up. The block is erased by drawing over it in colour 0, and drawn again in its new place.

What `INKEY$` gives back:

- a typable key is the one-character string (`"a"`, `"A"`, `"5"`, `" "`); use `UCASE$` to ignore case;
- `CHR$(13)` is Enter, `CHR$(27)` is Esc, `CHR$(8)` Backspace and `CHR$(9)` Tab;
- the arrow keys give one control character each: `CHR$(30)` up, `CHR$(31)` down, `CHR$(29)` left and `CHR$(28)` right. (QBasic returns a zero and a scan code, which a string here could not hold: a string ends at its first zero.)

Every call to `INKEY$` waits for the next video frame, so a loop that calls it runs at most 60 times a second: it is also your pacing. `INKEY$` needs the **v32kbd** keyboard device on its gamepad port (port 2 by default, which the emulator calls "Gamepad 3"; [chapter 2](02-getting-it-running.md)). **Ctrl-C** is never given to `INKEY$`: it stops the program.

## Time: TIMER

`TIMER` is the number of seconds since the program started, in steps of 1/60. To wait half a second:

```basic
T = TIMER + 0.5
DO
LOOP UNTIL TIMER > T
```

Waits shorter than about 0.04 s are pointless: the interpreter is already slower than that.

## Sound

The console's sound chip plays samples stored in the cartridge, and V32DOS carries one: a looping square wave. Every note is that wave played at another speed, so the sound is one voice, square, like an early PC speaker. (Sound is the one thing a screenshot cannot show; run these and listen.)

```basic
10 REM A tune, then a siren
20 PLAY "T140 O3 L8 C E G > C4 < G E C4"
30 PLAY "MB O4 L16 EFGAB"
40 FOR F = 400 TO 900 STEP 100
50   SOUND F, 2
60 NEXT F
70 BEEP
```

`PLAY` takes the QBasic music language:

| command | means |
|---|---|
| `A` to `G` | a note; `#` or `+` after it for a sharp, `-` for a flat, then a length (`C8`), then dots |
| `On` | octave 0 to 6 (`O3` starts at middle C; the default is `O4`) |
| `<` `>` | down or up one octave |
| `Ln` | default length: 1 whole, 2 half, 4 quarter, up to 64 |
| `Tn` | tempo in quarter notes a minute, 32 to 255 (default 120) |
| `Pn` | a pause of that length |
| `Nn` | a note by number: `N0` is a rest, `N1` the lowest C |
| `MN` `ML` `MS` | normal, legato or staccato |
| `MF` `MB` | foreground (the default: `PLAY` waits for the music) or **background** (it returns at once and the music plays on) |

Octave, tempo and length carry over from one `PLAY` to the next. Background mode (`MB`) is what a game wants: the music goes on while the program runs, up to 512 notes queued. `SOUND freq, ticks` plays that frequency (37 to 32767 Hz) for that many ticks of 1/18.2 second, after any queued music; `BEEP` is a quarter second at 800 Hz. A note can only start on a frame boundary, 1/60 s, so notes shorter than a frame are merged; the average tempo is exact.

## Speed

On the order of 1,000 to 1,500 simple lines a second means a plain loop of `PSET`s is slow. The rules that follow from that:

- **Use the big statements.** `LINE ... BF`, `CIRCLE` and `PAINT` cost one call however many pixels they cover; a thousand `PSET`s cost a thousand.
- Draw **horizontally**: runs of pixels on one row are merged into one rectangle.
- Keep fixed work **out** of inner loops, keep inner lines short, and put no comments inside them (a comment line still has to be read).
- `DIM` arrays once, at the top.
- **Erase what you drew** instead of redrawing the screen. The block above does this.

> [!NOTE]
> **Advanced:** the console's GPU draws textured rectangles and cannot read pixels back, so V32BASIC draws each run of same-coloured pixels as one scaled rectangle and keeps its own copy of the screen to answer `POINT` and `GET`. That is why `GET` and `POINT` are cheap and why the screen can be redrawn after text is cleared.

## Try it

1. **Everyone.** Run the shapes program. Change the circle's colour and the ellipse's aspect.
2. **Programmers.** In `KEYS.BAS`, stop the block leaving the screen (an `IF` before the move).
3. **Programmers.** Make the block move by itself, one step every half second (`TIMER`), and turn when a key is pressed.
4. **Students.** Draw a clock face: twelve marks with `LINE`, the angle of each from `SIN` and `COS`. Why are the `y` values of a circle the other way up from the maths you learned?
5. **Students.** Make a tiny sprite with `GET`, then move it across the screen with `PUT ..., XOR` so the background is not damaged. How many `PUT`s does one step cost?
6. **Advanced.** Animate with the palette alone: draw eight boxes in attributes 8 to 15, then rotate which EGA colour each attribute shows, 20 times a second.

Next: [reading a whole game](18-a-basic-game.md).

---

← [16. BASIC: a first program](16-basic-a-first-program.md) · [Index](README.md) · [18. A BASIC game](18-a-basic-game.md) →
