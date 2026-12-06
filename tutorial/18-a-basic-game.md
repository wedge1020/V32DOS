# 18. A BASIC game

**Readers:** programmers and students who have read chapters [16](16-basic-a-first-program.md) and [17](17-basic-graphics-and-sound.md). This chapter reads one real program, `NIBBLES.BAS`, the way you would read someone else's code to learn from it, and then suggests changes to make.

`NIBBLES.BAS` is a snake game for one or two players, 599 lines long. It is the V32BASIC port of the QBasic sample of the same name (the original is Microsoft's, 1990, and the file says so at the top). It is a good program to study because it is a **real** one: it had to be turned from a language with `SUB`s into one with only `GOSUB`, and from a text screen into graphics, and the notes at the top of the file say how. Open it in `EDIT` (copy it to the card first: [chapter 16](16-basic-a-first-program.md#programs-are-files)) and keep it beside this chapter. The listing is not reproduced here; the line numbers below are the file's own.

![a blue playing field with a red border, a short white snake in the middle and a yellow number at the right, with the player's name, lives and score at the top](img/nibbles-play.png)

## Contents

- [Running it](#running-it)
- [Reading the notes first](#reading-the-notes-first)
- [The shape of the file](#the-shape-of-the-file)
- [Subroutines without SUB](#subroutines-without-sub)
- [The data](#the-data)
- [The game loop](#the-game-loop)
- [Steering](#steering)
- [Moving a snake: a ring of positions](#moving-a-snake-a-ring-of-positions)
- [Why the screen is drawn the way it is](#why-the-screen-is-drawn-the-way-it-is)
- [Things to change](#things-to-change)
- [What the program teaches](#what-the-program-teaches)

## Running it

```text
MEM2:\>basic nibbles.bas
```

A title screen explains the keys. Any key continues to four questions: the number of players, the skill level (1 to 100), whether to speed up during play, and monochrome or colour. Then each level starts with a "Push Space" box. Player 1 steers with the arrow keys or I J K L, player 2 with W A S D (with one player, W A S D steer too), and P pauses. The snake grows when it eats the number and dies when it hits a wall or a snake.

## Reading the notes first

Lines 10 to 460 are comments, and they are the best part to start with. They list what changed from QBasic and why:

- every `SUB` and `FUNCTION` became a `GOSUB` routine, with parameters passed in global variables named after the routine;
- `TYPE` is gone, so each snake's fields became **parallel arrays** (`SnRow(1 TO 2)`, `SnCol`, `SnDir` and so on);
- the board is drawn on the `SCREEN 9` picture, because text cells cannot carry a moving image;
- the text screen has 24 rows, not 25, so the field is 46 rows high instead of 50, and the levels were moved to fit;
- the speed delay is computed from the skill level and waited out with `TIMER`.

When you port code, write notes like these. The decisions are what the next reader needs.

## The shape of the file

| lines | what is there |
|---|---|
| 10 to 600 | the notes, then a **routine index**: each routine's name and its line number |
| 610 to 810 | the variables, set up once. The notes explain the order: variables are found by a linear search, so those the game loop touches on every step are created first |
| 830 to 950 | the **main program**: ten lines that call the routines |
| 1000 onwards | the routines, one block each, each beginning with a comment line and ending with `RETURN` |

The routine index is a table of contents you can jump around by: `Intro 1310`, `GetInputs 2010`, `PlayNibbles 2510`, `Level 3210`, `HandleKey 5240`, `MoveSnake 5910` and so on, spaced 100 or more lines apart so that a routine can grow without renumbering.

## Subroutines without SUB

The pattern is the same everywhere. A routine's comment line names its inputs:

```text
5900 ' MoveSnake: advance snake a, erase its tail
```

The caller puts the input in the variable (`a` here), calls `GOSUB 5910`, and gets the result back in another global. There is no local variable, so every name must be unique across the whole program: that is why the names are prefixed (`Sx` for the one-point drawing routine, `Ct` for the centring one, `Es` for erasing a snake).

It is also why the file keeps a block of "variable list" lines at the top: the more a program shares, the more it needs a map.

## The data

Lines 700 to 810 set the data up with `DIM`:

- `Ar(1 TO 3680)` is the **board**: 80 columns by 46 rows, one cell per element, holding 1 where something is (a wall, a snake) and 0 where it is not. It records occupancy only; colours are never read back. To test whether a snake has hit something, the program looks up a cell;
- `BodyR` and `BodyC` hold the positions of every snake's body, 1000 entries for each of the two;
- `SnRow`, `SnCol`, `SnDir`, `SnLen`, `SnLives`, `SnScore` and others hold one entry per snake;
- `WrR1` ... `WrK` remember the wall rectangles of the level so the screen can be redrawn after a message box;
- `DgMask` is a **seven-segment** table: the number 0 to 9 is drawn as lines, and each element is a bit mask of which of the seven segments to light.

A two-dimensional board is stored one-dimensionally, the way chapter 16 suggested: row and column become one index with a multiplication and an addition.

## The game loop

`PlayNibbles` (line 2510) holds the game. Its structure, in words:

1. give each snake five lives and clear the bodies; start level 1;
2. an **outer** `DO` loop per life or level: reset the number, redraw the score, play the start jingle with `PLAY`;
3. an **inner** `DO` loop per step: if there is no number on the board, place one; wait until `TIMER` passes the time of the next step; read a key with `INKEY$` and hand it to the steering routine; move each snake one cell in its direction; test the cell it has moved into in `Ar()`, and either die or call the move routine;
4. when a snake dies, take a life, show a message, and replay the same level.

The wait is the interesting line: it spins on `TIMER` until the step time has come, then steps. That is a **fixed-rate loop**, and it is how speed is set: the delay is derived from the skill level (the notes give the formula). The interpreter cannot go faster than about one step per few frames, so the top skill levels all run at its limit.

## Steering

`HandleKey` (line 5240) turns a key into a direction. It first maps the arrow keys' control characters (30, 31, 29, 28 from [chapter 17](17-basic-graphics-and-sound.md#keys-while-the-program-runs-inkey)) onto the letters I, K, J and L, so that only one set of tests is needed. Then each key sets a direction (1 up, 2 down, 3 left, 4 right), **unless** the snake is already going the opposite way: a snake cannot reverse onto itself. That is a one-condition guard, and it is the sort of rule that is easy to forget in a first version.

The same routine handles `P`: pause is a message box that waits for the space bar.

## Moving a snake: a ring of positions

The cleverest part is `MoveSnake` (line 5910). A snake is a list of cells; every step it adds one at the head and drops one at the tail. The program does not shift an array; it keeps a **ring** (a circular buffer) of the last 1000 positions and two indexes into it. The head index advances by one, wrapped with `MOD 1000`; the tail is found by counting back `length` places from the head, again with `MOD`. The head cell is written and drawn; the tail cell is erased from the screen by drawing it in the background colour, then cleared in the table.

Growing is just increasing the length: the tail stops catching up. A snake of length 100 is the same cost per step as a snake of length 2, and no element is ever moved. Look at the arithmetic with a pencil: with a length of 3 and the head at index 998, where is the tail, and what happens when the head index wraps past 999?

## Why the screen is drawn the way it is

Each field cell is one filled rectangle on the `SCREEN 9` picture, eight pixels wide, drawn by the routine at line 1110 (`Set`: one point, given a row, column and colour). The number the snakes chase is drawn from **line segments** with the seven-segment table, not printed, because text on the graphics screen is a separate layer that cannot be erased without `CLS`.

For the same reason the message boxes are text, and when one is dismissed the whole field is redrawn from the remembered wall rectangles (`RedrawAll`, line 7010). So the program stores *how to draw the field again*, not what was on the screen: a pattern worth remembering whenever an overlay can't be cleanly removed.

## Things to change

Start with changes of one line, and work up:

1. **Colours.** `SetColors` (line 1210) holds the colours of the snakes, walls, background and boxes. Change them and run.
2. **Lives.** Find where each snake gets five lives. Give them three.
3. **Speed.** The delay between steps is computed from the skill level you type (a higher skill gives a shorter delay). Find the line, and see what changing its divisor does.
4. **A longer snake at the start.** The starting length is set in `Level`; make it longer.
5. **A sound.** Add a `BEEP` or a `PLAY` when the snake eats the number (`EatNumber`, line 5510).
6. **A new level.** `Walls` (line 3410) builds each level's walls from rectangles, using the helper routines. Add a level with a wall of your own, and check it can be completed.
7. **A high score.** There is no file I/O in V32BASIC, so a high score cannot be saved. Keep the best of a session in a variable and show it at the end; think about what you would need to save it permanently (a program that can write files, which is where chapters 19 to 22 come in).

## What the program teaches

- **Structure with `GOSUB`:** a routine per job, an index, one `RETURN` per routine, and names prefixed per routine.
- **Parallel arrays** instead of records, and a **flat array** instead of a grid.
- **A ring buffer** for something that grows at one end and shrinks at the other.
- **A fixed-rate loop** on `TIMER`.
- **Keeping the model separate from the screen:** the board `Ar()` is the truth; the picture is drawn from it.
- Writing **port notes** for the next reader.

Next, assembly: [your first command](19-asm-your-first-command.md).

---

← [17. BASIC: graphics and sound](17-basic-graphics-and-sound.md) · [Index](README.md) · [19. ASM: your first command](19-asm-your-first-command.md) →
