# V32BASIC

V32BASIC is the BASIC interpreter built into V32DOS. It is a QBasic-flavoured, line-oriented BASIC with text-mode I/O, EGA-style pixel graphics, PLAY/SOUND audio and keyboard polling through `INKEY$`. It is a program, `C:\DOS\BASIC.COM` (a loadable module, see MODULES.md), made from `mod/basic.c` (language core), `mod/basgfx.h` and `mod/gfx.h` (graphics) and `mod/snd.h` (sound). It runs on the Vircon32 fantasy console, with the v32kbd keyboard device for input.

This document is both a programmer's guide and a description of how the interpreter is put together. Where V32BASIC differs from QBasic it says so, because most BASIC code you will find was written for QBasic or GW-BASIC.

Contents: [Running programs](#running-programs) · [Program layout](#program-layout) · [Data types](#data-types-and-variables) · [Expressions](#expressions) · [Statement reference](#statement-reference) · [Functions](#function-reference) · [The text screen](#the-text-screen) · [Graphics](#graphics) · [Sound](#sound) · [Keyboard](#keyboard-and-timing) · [Errors](#errors) · [Limits](#limits) · [Differences from QBasic](#differences-from-qbasic) · [Performance](#performance) · [Implementation](#how-it-works) · [Examples](#examples)

---

## Running programs

Write the program as a plain text file, either with the V32DOS editor (`EDIT NAME.BAS`) or on your computer and copy it to a memory card with `v32mem`. Then run it from any V32DOS device (`MEM:`, `RAM:` or `CART:`):

```
MEM:\>BASIC GORILLA.BAS
```

- The file is read completely into memory first, so a program can be at most 256 KB.
- When the program ends, stops on an error, or runs off its last line, you are back at the DOS prompt.
- There is no interactive "immediate mode" and no `RUN`, `LIST`, `SAVE` or `NEW`. The editor and the DOS commands do that job.
- A graphics program that finishes on `SCREEN 9` leaves its picture up and shows "Press any key to continue" before returning to DOS, as QBasic does.
- Errors are printed as `BASIC error: <message> in line <n>` (the line is the program's own line number, if it has one) and the program stops.
- **Ctrl-C** stops a running program, between two lines (`BASIC error: Break in line N`). It is never seen by `INKEY$`. A loop that sits all on one line (`FOR ... : NEXT` with no line break inside) cannot be stopped until it ends.
- **ESC** (or Ctrl-C) while the program is waiting at an `INPUT` aborts the program ("Break").
- Lines are separated by LF, CR or CR LF. A program is text only; tokens are not stored.

---

## Program layout

```basic
10 REM a program
20 PRINT "Hello"; : PRINT " world"   ' two statements on one line
30 END
```

- **Line numbers are optional.** A leading integer is the line number, and the rest is the statement. Only lines that have a number can be the target of `GOTO` or `GOSUB`; a line without a number just runs in sequence. Numbers do not have to be ascending, but they should be unique. The *first* line with a given number wins.
- **No labels.** `GOTO`/`GOSUB` take line numbers only. The target may be an expression (`GOSUB 1000 + N * 100` works).
- `:` separates statements on a line.
- `REM text` and `' text` start a comment that runs to the end of the line. `'` also works after a statement.
- Case does not matter for keywords or variable names (`print`, `PRINT`, `Print`).
- Keep each line under 160 characters. There is no separate token limit: a token is at least one character, so any line that fits is lexed whole.
- `?` is a shortcut for `PRINT`.

Structured control flow (block `IF`, `SELECT CASE`, `DO`, `WHILE`, `FOR`) works without line numbers. `SUB`, `FUNCTION`, `DEF FN`, `TYPE` and `DECLARE` do not exist (`CONST` does). Use `GOSUB` routines and global variables (see [`GORILLA.BAS`](#examples), which uses a two-letter prefix per routine for its parameters and results).

---

## Data types and variables

| Suffix | Type | Notes |
|---|---|---|
| none | single | The default. Float arithmetic on the Vircon32 hardware. |
| `!` `#` | single | `#` (double) is accepted, but computed as single precision. |
| `%` `&` | integer | A whole number. Values are rounded to the nearest whole number when assigned. |
| `$` | string | |

- `DEFINT`, `DEFSNG`, `DEFDBL` and `DEFSTR` take letter ranges (`DEFINT A-Z`) and set the default type for names with no suffix.
- A variable is created on first use. Numbers start at 0 and strings at `""`.
- A name has up to 15 characters including its suffix, and the suffix is part of the name (`A`, `A%` and `A$` are three different variables).
- A program can use up to 512 variables and arrays together.
- `A` and `A()` are separate names in QBasic. Here an array must be created with `DIM`, or is auto-dimensioned `0 TO 10` the first time it is used with an index. Do not use the same name for a scalar and an array.
- **Numeric literals take no suffix**: `1E3` and `.5` are fine, `100000!` is an error. Numbers are decimal only, with no `&H` hex.
- Strings are NUL-terminated. They can hold any character from 1 to 255, and are limited only by free memory. Using `+` on strings concatenates.

### Arrays

```basic
DIM A(20)            ' elements 0 to 20
DIM B$(1 TO 9)       ' elements 1 to 9
DIM C(5), D%(2 TO 8) ' several at once
```

- **One dimension only.** A second dimension is an error ("Only one dimension for now"). Pack two-dimensional data yourself (`T(ROW * W + COL)`), or keep two arrays.
- Using an index outside the bounds is "Subscript out of range".
- Array elements are floats (or strings), so a big numeric array uses a word per element. `DIM` of an existing name is "Duplicate definition".

---

## Expressions

Operator precedence, from the tightest binding to the loosest:

| Level | Operators |
|---|---|
| 1 | `^` (the exponent must be a whole number, or "Bad exponent") |
| 2 | unary `-` and `+` |
| 3 | `*` `/` `\` `MOD` (all at one level, left to right) |
| 4 | `+` `-` (and `+` for strings) |
| 5 | `=` `<>` `<` `>` `<=` `>=` (numbers and strings) |
| 6 | `NOT` |
| 7 | `AND` |
| 8 | `OR` |

- `/` is a float divide; `\` is an integer divide; `MOD` is the integer remainder.
- Comparisons give `-1` for true and `0` for false, as in QBasic. `AND`, `OR` and `NOT` work on whole numbers bit by bit, so `NOT 0` is `-1`. `IF A AND B THEN` works for the usual true/false values.
- Strings compare by character code, so `"a" < "b"` is true.
- Mixing a number and a string is a "Type mismatch".
- Division by zero is an error.

### How numbers print

`PRINT` writes a positive number with a leading space and no trailing space (`PRINT 5; 6` gives ` 5 6`), a negative number with its minus sign, and up to 6 decimals with trailing zeros dropped (`1/3` is `0.333333`). There is no exponent notation: a number of 2,000,000,000 or more prints as `2000000000`. `STR$(n)` uses the same format, with the leading space for positives.

---

## Statement reference

Syntax: `[ ]` means optional, `...` means more of the same.

### Assignment and variables

| Statement | |
|---|---|
| `[LET] v = expr` | Assign. `LET` is optional. `v` may be an array element. |
| `DIM v(n)[, ...]` | Create arrays. See [Arrays](#arrays). |
| `SWAP a, b` | Exchange two variables of the same type. |
| `CONST name = expr[, name = expr ...]` | A named constant, numeric or string. The name cannot be assigned to afterwards (`INPUT`, `READ`, `FOR`, `SWAP`, `MID$` and `=` all give "Duplicate definition", as does a second `CONST` of the same name). A name with no suffix takes the type of its value: `CONST GREETING = "hi"` is a string. Later constants may use earlier ones (`CONST B = A + 1`). |
| `MID$(a$, start[, n]) = b$` | Overwrite part of `a$` with the start of `b$`, from character `start` (1-based), at most `n` characters, and never beyond the end of `a$` (its length does not change). `a$` may be an array element. A `start` below 1 or past the end of `a$` is "Illegal function call". |
| `DATA item[, item ...]` | Data for `READ`. The *whole rest of the line* is the data, so `DATA` must be the first statement on its line (it may have a line number). Items are numbers, quoted strings (`"a, b"`) or unquoted strings (blanks around them are dropped; they end at a comma). An empty item (`DATA 1,,3`) reads as 0 or `""`. A `'` outside quotes starts a comment. `DATA` lines may be anywhere in the program, also after `END`. |
| `READ v[, v ...]` | Assign the next DATA items in program order, across DATA lines. A number variable needs a number item ("Syntax error" otherwise); a string variable takes any item. Past the last item: "Out of DATA". |
| `RESTORE [line]` | Start `READ` again at the first `DATA` line (or the first one at or after line number `line`: "Undefined line number" if there is no such line). |
| `DEFINT / DEFSNG / DEFDBL / DEFSTR letter[-letter], ...` | Default types by first letter. |
| `RANDOMIZE [seed]` | Seed `RND`. With no seed it uses the frame counter. Note that `RANDOMIZE TIMER` as the *first* statement seeds with 0 (the timer has not started yet), so the first `RND` is exactly 0. Call `RANDOMIZE` with no argument instead. |

### Output

| Statement | |
|---|---|
| `PRINT [expr] [; or , expr] ...` | Print. `;` joins with no space, `,` jumps to the next 14-column zone, a trailing `;` or `,` suppresses the newline. `TAB(n)` and `SPC(n)` can appear in the list. `PRINT USING` is not supported. |
| `CLS` | Clear the screen. In graphics mode it also resets the colours and clears the picture. |
| `LOCATE row[, col]` | Move the text cursor (1-based; 24 rows by 80 columns). Cursor shape arguments are not accepted. |

### Input

| Statement | |
|---|---|
| `INPUT ["prompt"; \| ,] v[, v ...]` | Read a line from the keyboard and split on commas into the variables. `;` after the prompt adds `? `, `,` does not. A bad number prints "Redo from start" and asks again. At most 16 variables. ESC aborts the program. |
| `LINE INPUT ["prompt";] v$` | Read a whole line from the keyboard, commas and all, into a string variable. No `? `; the prompt must be a string literal. Up to 159 characters. ESC aborts the program. |
| `SLEEP [seconds]` | Wait that many seconds, or until a key is pressed. With 0 or no argument, wait for a key. Ctrl-C stops a timed `SLEEP` ("Break"). The key is used up. |

`INPUT$(n)` (see below) reads single keys without echo, and `INKEY$` polls for one.
Input can also come from a file: see [Files](#files).

### Control flow

| Statement | |
|---|---|
| `GOTO n` · `GOSUB n` · `RETURN` | Line numbers only (the target can be an expression). `GOSUB` must be the last statement on its line. `RETURN` with no `GOSUB` is an error. Up to 64 nested levels. |
| `IF c THEN stmt [ELSE stmt]` | One line; a statement list may follow `THEN` (`FOR`/`NEXT` and `GOSUB` included). `THEN` followed by a line number is a `GOTO`. |
| `IF c THEN` … `ELSEIF c THEN` … `ELSE` … `END IF` | Block form: put `THEN` last on the line. |
| `FOR v = a TO b [STEP s]` … `NEXT [v]` | The loop variable is a number. |
| `WHILE c` … `WEND` | |
| `DO [WHILE c \| UNTIL c]` … `LOOP [WHILE c \| UNTIL c]` | Test at the top or the bottom. |
| `EXIT FOR` · `EXIT DO` | Leave the innermost loop. |
| `SELECT CASE expr` … `CASE ...` … `CASE ELSE` … `END SELECT` | A `CASE` can list values (`CASE 1, 3`), ranges (`CASE 5 TO 9`), and relations (`CASE IS > 10`). Works on numbers and strings. |
| `END` · `STOP` | End the program. |

Blocks (`IF`, `FOR`, `WHILE`, `DO`, `SELECT`) nest to a limited depth, and each has its own error if it is not closed ("IF without END IF" and so on). **Do not leave a block with `GOTO` or `RETURN`**: the interpreter does not unwind the block, so it leaks an entry on its nesting stack. Use `EXIT FOR`/`EXIT DO` or a flag instead.

### Graphics, sound

See [Graphics](#graphics) and [Sound](#sound): `SCREEN`, `COLOR`, `PALETTE`, `PSET`, `LINE`, `CIRCLE`, `PAINT`, `GET`, `PUT`, `PLAY`, `SOUND`, `BEEP`; and [Gamepads and frames](#gamepads-and-frames): `VSYNC`.

---

## Function reference

**Math:** `ABS(x)` `SGN(x)` `INT(x)` (floor) `FIX(x)` (truncate) `CINT(x)` `CLNG(x)` (round to the nearest whole number, **halves to the even one**: `CINT(2.5)` is 2, `CINT(3.5)` is 4, `CINT(-2.5)` is -2; `CINT` gives "Overflow" outside -32768 to 32767, `CLNG` outside 32 bits) `SQR(x)` `SIN(x)` `COS(x)` `TAN(x)` `ATN(x)` (radians) `RND` · `RND(n)` (a number in 0 to <1; the argument is ignored).

**Strings:**

| Function | Result |
|---|---|
| `LEN(s$)` | length |
| `LEFT$(s$, n)` `RIGHT$(s$, n)` | first or last `n` characters |
| `MID$(s$, start[, n])` | substring (start is 1-based) |
| `INSTR(s$, find$)` · `INSTR(start, s$, find$)` | position of `find$` (0 if absent) |
| `CHR$(n)` `ASC(s$)` | character code conversion |
| `STR$(n)` `VAL(s$)` | number ↔ string (`VAL("12abc")` is 12) |
| `UCASE$(s$)` `LCASE$(s$)` | case conversion |
| `LTRIM$(s$)` `RTRIM$(s$)` | `s$` without its leading or trailing blanks (spaces only) |
| `HEX$(n)` `OCT$(n)` | the number, rounded to a whole one, in hexadecimal (capitals) or octal. A negative number gives its two's complement: 16 bits from -1 to -32768 (`HEX$(-1)` is `FFFF`), else 32 bits. Beyond 32 bits: "Overflow". |
| `INPUT$(n)` | `n` keys (1 to 255), waiting for each, with no echo. Keys come as `INKEY$` gives them (arrows as control characters, Enter as `CHR$(13)`); the function keys are skipped. Ctrl-C does not stop it (the keyboard sends the same code as the left arrow). |
| `INPUT$(n, [#]f)` | `n` characters from input file `f` ("Input past end of file" if there are fewer) |
| `EOF(f)` | -1 if every character of input file `f` has been read, else 0 |
| `SPACE$(n)` `STRING$(n, c)` | repeated characters; `c` is a code or a one-character string |

`LSET`, `CSNG` and `LOG`/`EXP` are not available.

**Other:** `TIMER` (seconds since the program started; it counts in 1/60 s steps) · `FRAMES` · `INKEY$` · `POINT(x, y)` (see [Graphics](#graphics)) · `PAD` `PADPRESSED` `PADHELD` `STICK` `STRIG` (see [Gamepads and frames](#gamepads-and-frames)).

---

## Files

A program can read and write text files on any V32DOS drive (`MEM:`, `RAM:`, `CART:` for reading, `C:`, the current directory when no drive is given). The files are plain text: a line ends with LF (output writes LF; input also takes CR or CR LF).

| Statement | |
|---|---|
| `OPEN name$ FOR INPUT \| OUTPUT \| APPEND AS [#]n` | Open a file as file number `n` (1 to 8). `INPUT` reads (the file must exist: "File not found"); `OUTPUT` creates it or empties it; `APPEND` keeps the old text and adds to the end (the file is made if it does not exist). `name$` is any string expression with a V32DOS path (`"ram:\work\data.txt"`). |
| `CLOSE [[#]n [, [#]n ...]]` | Close those files, or every file with no number. Closing a number that is not open does nothing. An output file reaches the disk when it is closed (a disk that is full is reported here: "Disk full"). Files still open when the program ends, stops or fails are closed by the interpreter. |
| `PRINT #n, ...` | `PRINT` into the file: the same formats, `;` `,` `TAB` and `SPC`, and the zones count from the start of the file's line. `PRINT #n` alone writes an empty line. |
| `WRITE #n, a, b$, ...` | One line with the items separated by commas, strings in quotes and numbers with no leading blank, so that `INPUT #` can read them back. `WRITE` with no `#` writes to the screen in the same form. |
| `INPUT #n, v[, v ...]` | Read fields from the file into variables. A field ends at a comma or the end of a line; a field that starts with a quote ends at the closing quote (so it may hold commas). Blanks and empty lines before a field are skipped. An empty field is 0 or `""`. A number variable needs a number ("Syntax error" otherwise). At the end of the file: "Input past end of file". |
| `LINE INPUT #n, v$` | The next line, whole, without its line end. At the end of the file: "Input past end of file". Lines are cut at 255 characters. |

Functions: `EOF(n)` (true when nothing is left to read) and `INPUT$(count, #n)`. The usual loop:

```basic
OPEN "ram:\notes.txt" FOR INPUT AS #1
WHILE NOT EOF(1)
  LINE INPUT #1, L$
  PRINT L$
WEND
CLOSE #1
```

A file is read into memory when it is opened (and an output file is written out when it is closed), one character at a time through the V32DOS file calls, so it makes no difference whether the volume is word- or byte-addressed or compressed. There are at most 8 files open at once, and V32DOS itself has 8 handles in all (a redirection or batch file running `BASIC` uses one of them): "Too many files" when they run out. Opening a file that is already open under another number is "File already open", as is reusing a number. Errors: "File not found", "Bad file number" (number outside 1 to 8, or not open), "Bad file mode" (`PRINT #` or `WRITE #` on an input file, `INPUT #`, `LINE INPUT #`, `EOF` or `INPUT$` on an output file), "File already open", "Input past end of file", "Path not found" (a bad drive or directory), "Permission denied" (a read-only drive such as `CART:`), "Disk full", "Disk not ready" (no card), "Too many files", "Device I/O error". Random-access files (`FOR RANDOM`, `GET #`, `PUT #`, `LOF`, `SEEK`) and binary files do not exist.

---

## The text screen

The text layer is an 80 × 24 grid (8 × 15 pixel cells) drawn with the BIOS font.

- `COLOR fg[, bg]` selects the text colours. Both are attributes 0–15 (values above 15 wrap around), the same 16 palette slots that the graphics use (see below).
- `PRINT` and `LOCATE` use the grid. Output that reaches the bottom row scrolls the screen (in text mode).
- On the graphics screen the text is a separate layer **on top of** the pixels. The two are independent: `GET` does not capture the text, `PUT` does not erase it, and the text background is a flat colour from the palette (the `COLOR` background).

---

## Graphics

### Modes

| Statement | |
|---|---|
| `SCREEN 0` | Text mode (the default). 80 × 24, 16 colours. |
| `SCREEN 9` | 640 × 350 pixels, 16 attributes drawn from a 64-colour EGA palette. Text still works on top (rows 1–24). |

Any other mode is an "Illegal function call". Both modes clear the screen and reset the palette, and the extra `SCREEN` arguments (colour switch, pages) are accepted and ignored. When a program ends, V32DOS restores the text screen and palette.

### Colours and palette

An *attribute* is a number 0–15 that selects one of 16 slots; the palette maps each slot to one of 64 EGA colours.

The default attribute to colour table:

| attr | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| EGA | 0 | 1 | 2 | 3 | 4 | 5 | 20 | 7 | 56 | 57 | 58 | 59 | 60 | 61 | 62 | 63 |

An EGA colour number 0–63 has six bits, `rgbRGB`. Each channel is `(high bit × 2 + low bit) × 85`:

```
R = (bit2*2 + bit5) * 85      G = (bit1*2 + bit4) * 85      B = (bit0*2 + bit3) * 85
```

`PALETTE attr, ega` changes a slot, and everything drawn with that attribute changes colour at once. `PALETTE` with no arguments restores the defaults. Changing attribute 0 changes the background.

### Drawing statements

Coordinates are whole pixels (fractions are rounded); anything off the screen is clipped. `c` is an attribute 0–15 and defaults to the current foreground.

| Statement | |
|---|---|
| `PSET (x, y)[, c]` | Draw one pixel. |
| `POINT(x, y)` | The attribute at a pixel, or `-1` if off the screen. |
| `LINE (x1, y1)-(x2, y2)[, c[, B \| BF]]` | A line. `B` draws a rectangle outline and `BF` a filled one. |
| `CIRCLE (x, y), r[, c[, start, end[, aspect]]]` | A circle, ellipse or arc. Angles are in radians, counter-clockwise from 3 o'clock. `start > end` wraps through 0. Leave an argument empty to skip it (`CIRCLE (x, y), r, c, , , 0.5`). The default aspect is 1.0 (square pixels), not QBasic's 0.729. An aspect below 1 gives a flat ellipse (`ry = r * aspect`), above 1 a tall one (`rx = r / aspect`). The sign of the aspect is ignored. |
| `PAINT (x, y)[, c[, border]]` | Fill the area around a point. The fill spreads until it meets the border colour, which defaults to the paint colour `c` (as in QBasic), so draw the outline in the colour you paint with, or name the outline's colour in `border`. "PAINT area too complex" means the internal fill stack ran out. |
| `GET (x1, y1)-(x2, y2), array` | Save a rectangle. |
| `PUT (x, y), array[, action]` | Draw a saved rectangle with its upper-left corner at `(x, y)`. The action is `PSET` (overwrite, including background pixels), `OR`, `AND` or `XOR` (the default, as in QBasic). `XOR` twice restores the screen, which makes it a good sprite eraser. |

### GET and PUT arrays

A picture is stored in an ordinary numeric array: element 0 is the width, element 1 is the height, followed by one element per pixel (its attribute), row by row. The array must be dimensioned for at least `width * height + 2` elements:

```basic
DIM SPR(0 TO 402)          ' enough for 20 x 20
GET (10, 10)-(29, 29), SPR
PUT (100, 50), SPR, PSET
```

(In QBasic the array holds a packed bit-plane format, so the size formulas and the contents differ. Do not peek at the data.)

### Implementation notes

The Vircon32 GPU draws textured quads only and cannot read pixels back. So V32BASIC draws each run of same-coloured pixels as one scaled rectangle (a solid block of the BIOS font, tinted) and keeps a shadow copy of the picture in RAM, one word per pixel, for `POINT`, `GET`, `PUT` and `PAINT`. A palette change repaints only the pixels of the attributes that changed. The GPU can draw about 9 screens' worth of pixels per frame; the interpreter ends the frame early when the budget runs low, so a heavy drawing loop slows down rather than dropping pixels.

---

## Sound

The SPU plays sounds stored in the cart, so the cart contains one sound (`tone.wav`, a looping square wave) and every note is that sound played at a different speed. See `mod/snd.h`.

### PLAY

`PLAY "commands"` plays music using the QBasic music language. Spaces and `;` are ignored.

| Command | Meaning |
|---|---|
| `A`–`G` | A note. Follow with `#` or `+` for a sharp, `-` for a flat, then an optional length (`C8`) and any number of dots. |
| `On` | Octave 0–6. `O3` starts at middle C. The default is `O4`. |
| `<` `>` | Down or up one octave. |
| `Ln` | Default note length: 1 whole, 2 half, 4 quarter … 64. The default is 4. |
| `Tn` | Tempo in quarter notes per minute, 32–255. The default is 120. |
| `Pn` | A pause of length `n` (1–64, dots allowed). |
| `Nn` | A note by number, 0–84. `N0` is a rest; `N1` is the lowest C. |
| `MN` `ML` `MS` | Normal (7/8 of the note sounds), legato (the whole note) or staccato (3/4). |
| `MF` `MB` | Foreground (the default): `PLAY` waits until the music finishes. Background: `PLAY` returns at once and the music plays on while the program runs. |

Octave, tempo, length and mode carry over from one `PLAY` to the next, and reset when the program starts. An unknown command is "Illegal function call". Up to 512 notes can be queued in background mode, after which `PLAY` waits for room.

```basic
PLAY "MB T160 O2 L8 CDEDCD L4 ECC"     ' plays while the program continues
PLAY "MF O4 L16 AB>C"                  ' waits
```

A note can only start on a frame boundary (1/60 s), so notes shorter than a frame are merged. The average tempo is exact.

### SOUND and BEEP

`SOUND freq, ticks` plays `freq` Hz (37–32767) for `ticks` clock ticks (18.2 per second) and waits for it, after any queued background music. `BEEP` is a quarter-second 800 Hz tone. The sound is a plain square wave, so there is one voice: a new note replaces the old one.

---

## Keyboard and timing

### INKEY$

`INKEY$` returns the next key press, or `""` if there is none:

- Typable keys give the one-character string (`"a"`, `"A"`, `"5"`, `" "`).
- `CHR$(13)` is Enter, `CHR$(27)` Esc, `CHR$(8)` Backspace, `CHR$(9)` Tab.
- The arrow keys give one control character each: `CHR$(30)` up, `CHR$(31)` down, `CHR$(29)` left, `CHR$(28)` right. (QBasic returns `CHR$(0)` plus a scan code, but a V32BASIC string ends at its first NUL, so that cannot be represented. Port with `K$ = CHR$(30)` etc.)

```basic
DO
  K$ = INKEY$
  IF K$ = CHR$(29) THEN X = X - 1
  IF K$ = CHR$(28) THEN X = X + 1
LOOP UNTIL K$ = CHR$(27)
```

Each `INKEY$` waits for the next video frame, so a loop that calls it is paced to 60 times a second. `INKEY$` needs the **v32kbd** device on the keyboard's gamepad port (port 2 by default). With only the on-screen keyboard it always returns `""`. The keyboard device holds one event per frame, so the interpreter reads it between program lines. A busy program therefore does not lose key presses, even if it does not call `INKEY$` often.

### TIMER

`TIMER` is the number of seconds since the program started, in steps of 1/60 s. To pause for a time, wait on `TIMER`:

```basic
T = TIMER + 0.5
DO
LOOP UNTIL TIMER > T
```

(A waiting loop like this is fine at 0.04 s or more. Below that, the interpreter is already slower than the wait.)

### Gamepads and frames

For games (tutorial chapter 23). They need V32DOS `20261213-dev` (API version 20): an older system stops with "Needs a newer
V32DOS". The names and button numbers are those of the v32basic cartridge BASIC.

| | |
|---|---|
| `VSYNC` | Show the frame and wait for the next one (60 a second): the end of a game loop. Ctrl-C stops the program here ("Break"). |
| `FRAMES` | Frames since power on, an integer, 60 a second: for timers, blinking, `RANDOMIZE FRAMES`. |
| `PAD(b[, port])` | -1 while button `b` is held on gamepad `port` (default 0), else 0. |
| `PADPRESSED(b[, port])` | -1 only on the frame `b` went down. |
| `PADHELD(b[, port])` | The frames `b` has been held; 0 while it is up. |
| `STICK(n)` | QBasic's joystick from the d-pad: `n` 0 and 1 are x and y of pad 0, 2 and 3 of pad 1; 1 (left or up), 100 (centre) or 200 (right or down). |
| `STRIG(n)` | QBasic's triggers: `n` 1 is -1 while A of pad 0 is down, 0 is -1 if A was pressed since the last `STRIG(0)`; 2 and 3 the same for pad 1; 4 to 7 the same with B. |

Buttons: 0 left, 1 right, 2 up, 3 down, 4 A, 5 B, 6 X, 7 Y, 8 L, 9 R, 10 START (name them with `CONST`; beware that
names ignore case, so `CONST BY = 7` and a variable `by` clash). A port of 0 to 3 that has the v32kbd keyboard reads the
keyboard as a pad (arrows or WASD, Space = A, X = B, Esc = Y, Enter = START). A key that is down when the program starts
(the Enter that started it) counts as up until it is released and pressed again.

---

## Errors

A runtime error stops the program and prints `BASIC error: <message> in line <n>`. The messages:

| Message | Cause |
|---|---|
| Syntax error | The statement does not parse. |
| Type mismatch | A number where a string is needed or the reverse, or a non-numeric array for `GET`/`PUT`. |
| Illegal function call | An argument is out of range (`LOCATE`, `CHR$`, `SCREEN`, `PLAY`, `SOUND`, ...). |
| Undefined line number | A `GOTO`/`GOSUB` target that is not in the program. |
| RETURN without GOSUB · NEXT without FOR · WEND without WHILE · LOOP without DO … | Unbalanced structure. |
| FOR without NEXT · WHILE without WEND · IF without END IF · SELECT without END SELECT · DO without LOOP | A block that is never closed. |
| Too many nested GOSUB / FOR / WHILE / DO / IF / SELECT | Nesting deeper than 64. |
| Subscript out of range · Bad subscript range · Not an array · Array name expected · Duplicate definition | Array problems. |
| Only one dimension for now | A second array dimension. |
| Division by zero · Bad exponent | Arithmetic. |
| Too many variables | More than 512 names. |
| Out of memory | No heap left (arrays and strings). |
| Unexpected character · Unterminated string · Name too long · Too much text in one line | Lexical problems. |
| GET array too small · PUT of an empty picture · PUT action expected · PAINT area too complex · B or BF expected | Graphics problems. |
| Out of DATA · Overflow | `READ` with no DATA left; `CINT`, `CLNG`, `HEX$`, `OCT$` of a number that does not fit. |
| File not found · Path not found · Permission denied · Disk full · Disk not ready · Too many files · Device I/O error | A file could not be opened, written or closed. |
| Bad file number · Bad file mode · File already open · Input past end of file | File statements, see [Files](#files). |
| Break | Ctrl-C while running, ESC or Ctrl-C during `INPUT`. |

---

## Limits

| | |
|---|---|
| Program size | 262,144 bytes and 2,048 lines |
| Line length | 160 characters |
| Variables and arrays | 512 names |
| Nesting (GOSUB, FOR, WHILE, DO, IF, SELECT) | 64 |
| String literals in one line | 512 characters |
| Variables in one `INPUT` | 16 |
| Characters in a `LINE INPUT` from the keyboard | 159 (255 from a file) |
| Characters in one `INPUT #` field | 159 |
| Open files | 8 (file numbers 1 to 8) |
| `DATA` line | 159 characters, like any line |
| Name length | 15 characters |
| Array dimensions | 1 |
| Printed number | 6 decimals, whole part below 2,000,000,000 |
| Screen | 80 × 24 text; 640 × 350 pixels in `SCREEN 9` |
| Queued background notes | 512 |

---

## Differences from QBasic

Not supported: `SUB`/`FUNCTION`/`DECLARE`, `TYPE`, `DEF FN`, `ON ERROR`, `PRINT USING`, labels, `CALL`, random-access and binary files (`FOR RANDOM`/`BINARY`, `GET #`, `PUT #`, `SEEK`, `LOF`), `PEEK`/`POKE`/`DEF SEG`, `VIEW`, `WINDOW`, `DRAW`, `LSET`, `CSNG`, `LOG`/`EXP`, multi-dimensional arrays, `SHARED`, `STATIC`, and screen modes other than 0 and 9.

Different behaviour:

- `CINT` and `CLNG` round halves to even, as QBasic does, but plain assignment to a `%` variable still rounds halves away from zero (`A% = 2.5` gives 3).
- `DATA` is only recognized as the first statement of a line, and takes the rest of the line. A `'` outside quotes in a `DATA` line starts a comment.
- `INPUT$(n)` has no Ctrl-C (see above); `INPUT #` into a number variable stops with "Syntax error" on a bad number where QBasic stores 0.
- Files are text only, written with LF line ends (QBasic writes CR LF), and a file is held whole in memory while it is open.
- A name written with `CONST` and no suffix takes the type of its value.

- `*`, `/`, `\` and `MOD` have the same precedence (QBasic ranks `\` below `*` and `/`, and `MOD` below `\`). Parenthesize mixed expressions.
- `#` and `&` types are not extra precision: everything is single precision.
- `1E10` and larger print as 2000000000; there is no exponent output.
- `GET` arrays hold one attribute per element rather than packed bit-planes.
- The `CIRCLE` default aspect is 1.0.
- Text is a separate layer over the graphics.
- `PLAY` is a single-voice square wave.
- `RND` accepts an argument but ignores it (`RND(0)` does not repeat the last value).
- A block left by `GOTO` or `RETURN` leaks a stack entry (use `EXIT FOR`/`EXIT DO`).
- Strings are only freed when a variable is re-assigned, so a program that builds many new strings in a loop slowly uses up memory.

---

## Performance

V32BASIC re-reads each line from its source text every time it runs (see below), on a CPU that does 250,000 cycles per frame. Expect on the order of **1,000 to 1,500 simple lines per second** (measured: a 2,000-pass empty `FOR` loop takes about 1.5 s). That is plenty for turn-based games and animation of a few objects, but a full-screen redraw in BASIC is slow. Some hints:

- Use big primitives (`LINE ... BF`, `CIRCLE`, `PAINT`) rather than many `PSET`s. Each primitive costs one call, however many pixels it covers.
- Put fixed work outside the inner loop, and keep inner-loop lines short and without comments (a comment line still has to be read).
- Write `DIM` arrays once up front and reuse them.
- Do not pace with `TIMER` waits shorter than about 0.04 s.
- Short `PSET` runs on the same row are merged into one rectangle, so draw horizontally when you can.

---

## How it works

### Overall design

The interpreter is one C file of about 5,000 lines plus the graphics and sound modules, built with v32c++ into the V32DOS cart. It is a plain *tree-less* interpreter:

1. **Loading** (`bas_load`). The file is read into one block. Each line is split off, an optional leading number is stored as the line's number, and the text is kept as is.
2. **Lexing** (`bas_lex`). A line is turned into an array of tokens (number, string, identifier, keyword, operator) the first time it is reached, and the tokens are kept in a heap block of their own (`bas_lines[n].toks`, with the line's strings and names after them), so every later pass through the line costs nothing. Keywords are found through a first-letter index and the search stops at the first match. A line with a lexical error is not cached (the program stops there anyway), and neither is a line that would take the program's cache past `BAS_CACHE_MAX` (262,144 words) or that `malloc` cannot hold: those are lexed again on every pass, as they all were before. The cached tokens are never changed while the program runs (apart from a variable pointer each identifier token remembers, below). A `DATA` line is the exception: the lexer (`bas_lex_raw`, through `bas_data_text`) keeps everything after the word as one string token, and `READ` finds its items by scanning the lines' text for `DATA` (`bas_data_next`), with a line index and an offset as its pointer, so it never lexes a line the program has not reached. Files (`bas_st_open` and friends) keep a small table of the open ones, `bas_files[]`; `PRINT #` and `WRITE #` run the screen-printing code with `bas_ofile` set, which makes `bas_outc` write to the file instead. In a line with a single-line `IF`, the lexer turns the `ELSE` tokens that belong to it (or to an `IF` nested in its branch) into `TK_EOL` tokens whose `ival` is `KW_ELSE` (`bas_mark_else`), so a statement in the branch ends at its `ELSE` exactly as at the end of the line, however the statement was reached: a `FOR` loop in the branch jumps back into the line, a `GOSUB` returns into it. `bas_st_if` finds its `ELSE` by that mark and runs the `ELSE` branch by stepping over it. Token positions are the same indexes as before, so the `{line, pos}` pairs on the control stacks do not change. The cache is freed with the program (`bas_cleanup`). On `examples/BENCH.BAS` this took the run from 524 M instructions to 94 M (`python3 tools/profile.py basic`).
3. **Parsing and running.** A recursive-descent parser evaluates expressions directly while it parses them (`bas_expr_or` → `and` → `not` → comparison → `add` → `mul` → `unary` → `pow` → `atom`). Statements are executed as they are parsed (`bas_exec_stmt` dispatches on the keyword). There is no syntax tree and no bytecode.
4. **Control flow** uses a stack of frames for `FOR`, `WHILE`, `DO`, `IF`, `SELECT` and `GOSUB`. A statement returns one of a few codes (continue, jump, next line, end, error) to the run loop in `bas_run`.
5. **Variables** are a flat table of up to 512 entries, searched by name (with a quick first-characters test) only the first time a token is run: the token then keeps a pointer to its entry (`bas_tok_var`), which stays valid because entries are only ever added. `NEXT I` compares those pointers instead of names. An array keeps its bounds and a pointer to a heap block of floats or strings.

Between lines, `bas_run` calls `snd_pump()` and `kbd_update()`, so the v32kbd device is read every frame and background music keeps playing, whatever the program is doing.

### Source files

| File | Contents |
|---|---|
| `mod/basic.c` | Keyword table, lexer, expression parser, statements, `BASIC` command, run loop. |
| `mod/basgfx.h` | Parsing and dispatch of `SCREEN`, `COLOR`, `PALETTE`, `PSET`, `LINE`, `CIRCLE`, `PAINT`, `GET`, `PUT`, `POINT()`, `PLAY`, `SOUND`, `BEEP`. |
| `mod/gfx.h` | The pixel screen: the shadow framebuffer, rectangle drawing, line, circle and fill algorithms, palette, text-layer handling. |
| `mod/snd.h` | The note queue and PLAY parser, tone playback on an SPU channel. |
| `tone.wav` | The cart's sound: a square wave (32 samples per cycle, looped). |
| `V32DOS.c` | Includes everything; carries the `#sound SND_TONE "tone.wav"` hint. |

### Adding a statement

1. Add a `KW_...` number and its name to `bas_kwnames[]` in `basic.c` and bump `KW_COUNT`. The name table and the numbers must match.
2. Add a `case KW_...:` in `bas_exec_stmt` that calls your handler. A handler takes the token position (`int *tp`), consumes its own arguments (with `bas_expr` for numbers and strings), and returns `BR_CONT` or `BR_ERR` (after calling `bas_error("message")`).
3. If it is a function that returns a value, handle it in `bas_expr_atom` instead.

---

## Examples

**Guess the number**

```basic
10 RANDOMIZE
20 N = INT(RND * 100) + 1
30 TRIES = 0
40 INPUT "Your guess"; G
50 TRIES = TRIES + 1
60 IF G < N THEN PRINT "Higher"
70 IF G > N THEN PRINT "Lower"
80 IF G <> N THEN 40
90 PRINT "Got it in"; TRIES; "tries"
```

**Moving a box with the arrow keys**

```basic
10 SCREEN 9
20 X = 300: Y = 170
30 LINE (X, Y)-(X + 19, Y + 19), 14, BF
40 K$ = INKEY$
50 IF K$ = "" THEN 40
60 LINE (X, Y)-(X + 19, Y + 19), 0, BF
70 IF K$ = CHR$(29) THEN X = X - 4
80 IF K$ = CHR$(28) THEN X = X + 4
90 IF K$ = CHR$(30) THEN Y = Y - 4
100 IF K$ = CHR$(31) THEN Y = Y + 4
110 IF K$ <> CHR$(27) THEN 30
120 SCREEN 0
```

**Sprites with GET and PUT**

```basic
10 SCREEN 9
20 DIM S(0 TO 402)
30 CIRCLE (10, 10), 8, 14
40 PAINT (10, 10), 14
50 GET (0, 0)-(19, 19), S
60 LINE (0, 0)-(19, 19), 0, BF
70 FOR X = 0 TO 600 STEP 4
80   PUT (X, 100), S, PSET
90 NEXT X
```

**Music while working**

```basic
10 PLAY "MB T140 O3 L8 CDEFGAB>C"   ' returns at once
20 FOR I = 1 TO 20
30   PRINT "working..."; I
40 NEXT I
```

**A complete program:** `examples/GORILLA.BAS` is IBM's QBasic Gorillas converted to V32BASIC. It uses `GOSUB` routines with global parameters, `GET`/`PUT` sprites, `CIRCLE` arcs, `PAINT`, `POINT` collision tests, `INKEY$` number entry and background `PLAY`. See `GORILLA-PORT-NOTES.md` for what was changed in the conversion and why.

---

## Known issues

- Leaving a block with `GOTO` or `RETURN` leaks a nesting-stack entry.
- Strings are not garbage-collected, except for the old value when a variable is assigned again.
- There is no way to stop a runaway loop except resetting the console.
- Earlier V32DOS builds had five interpreter bugs (no `^` operator, `DIM A(n)` creating `n..n`, top-tested `DO WHILE/UNTIL ... LOOP`, two-argument `INSTR`, and the second value of `CASE 1, 3`). They are fixed by `basic-fixes.patch`. If your copy still has them, apply it.
