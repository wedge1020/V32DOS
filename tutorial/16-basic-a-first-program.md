# 16. BASIC: a first program

**Readers:** programmers new to the console, students, and anyone who has typed a BASIC program before. You need [chapter 7](07-writing-text-with-edit.md) (the editor) and [chapter 4](04-the-prompt-drives-and-files.md) (drives and files). No other programming knowledge is assumed.

V32DOS carries a BASIC interpreter, `BASIC.COM`. It is the quickest way to get a program running on the console: you write a text file, you type `BASIC NAME.BAS`, and it runs. This chapter is the language; [chapter 17](17-basic-graphics-and-sound.md) adds pictures, keys and sound; [chapter 18](18-a-basic-game.md) reads a whole game.

## Contents

- [What V32BASIC is, and is not](#what-v32basic-is-and-is-not)
- [Your first program](#your-first-program)
- [Numbers print with a space](#numbers-print-with-a-space)
- [Variables](#variables)
- [Loops](#loops)
- [Asking questions: INPUT and IF](#asking-questions-input-and-if)
- [A game: guess the number](#a-game-guess-the-number)
- [Routines, arrays and strings](#routines-arrays-and-strings)
- [When it goes wrong](#when-it-goes-wrong)
- [Programs are files](#programs-are-files)
- [Try it](#try-it)

## What V32BASIC is, and is not

It is a QBasic-flavoured BASIC: text input and output, structured `IF`, `FOR`, `WHILE`, `DO` and `SELECT CASE`, strings, arrays, graphics and sound. If you know QBasic or GW-BASIC most of what you remember works.

It is **not** an interactive BASIC. There is no `>` prompt where you type `PRINT 2+2` and no `RUN`, `LIST`, `SAVE` or `NEW`. The editor and the DOS commands do those jobs: `EDIT` writes the program, `BASIC FILE.BAS` runs it, and the file is the saved program. When it ends (or fails) you are back at the DOS prompt.

Things it does not have, which matter when you port a program: no `SUB` or `FUNCTION` (use `GOSUB`), no `PRINT USING`, no random-access or binary files (text files with `OPEN`, `PRINT #`, `INPUT #` and `LINE INPUT #` do work, and so do `DATA`/`READ`, `LINE INPUT` and `CONST`). Arrays have one dimension. The full list, with the limits, is in `docs/V32BASIC.md`.

## Your first program

At the prompt, make the file with the editor ([chapter 7](07-writing-text-with-edit.md)):

```text
MEM2:\>edit hello.bas
```

and type these three lines, then save and leave:

```basic
REM The first program
PRINT "Hello, world!"
PRINT "2 + 3 ="; 2 + 3
```

Run it:

```text
MEM2:\>basic hello.bas
Hello, world!
2 + 3 = 5
```

`REM` starts a comment (so does a single quote, `'`, which may also follow a statement). `PRINT` writes; a semicolon joins the items without a gap. **Line numbers are optional**: a line starts with a number only if some `GOTO` or `GOSUB` needs to jump to it. Case does not matter for keywords or names. `?` is short for `PRINT`.

## Numbers print with a space

`PRINT` writes a positive number with a space in front and nothing after:

```basic
PRINT "Got it in"; 6; "tries."
```

prints `Got it in 6tries.` Put the space in your string:

```basic
PRINT "Got it in"; 6; " tries."
```

(A negative number prints its minus sign where the space would be. Up to six decimals show, trailing zeros dropped: `1/3` prints `0.333333`.) This is the one habit that differs most from what people expect, and every program in this chapter has a space in a string for it.

A comma instead of a semicolon jumps to the next 14-column zone; a `;` at the very end of a `PRINT` keeps the next one on the same line.

## Variables

A variable is made the first time you use it; a number starts at 0 and a string at `""`. The last character of the name says what it holds:

| name | holds |
|---|---|
| `A`, `TOTAL` | a number (single precision: the console's float) |
| `N%` | a whole number |
| `NAME$` | a string |

`A`, `A%` and `A$` are three different variables. Names are up to 15 characters. `DEFINT A-Z` makes every name a whole number by default. Strings join with `+`, and the usual functions are there: `LEN`, `LEFT$`, `RIGHT$`, `MID$` (the first character is 1), `INSTR`, `UCASE$`, `LCASE$`, `CHR$`, `ASC`, `STR$`, `VAL`. The operators are `+ - * /` (`/` is a real divide), `\` (a whole-number divide), `MOD`, and `^` (the exponent has to be a whole number).

> [!WARNING]
> Here `*`, `/`, `\` and `MOD` all have **one** level of precedence, evaluated left to right. QBasic ranks them differently. Put in parentheses when you mix them.

## Loops

```basic
' A multiplication table
FOR I = 1 TO 5
  FOR J = 1 TO 5
    PRINT I * J;
  NEXT J
  PRINT
NEXT I
```

```text
MEM2:\>basic table.bas
 1 2 3 4 5
 2 4 6 8 10
 3 6 9 12 15
 4 8 12 16 20
 5 10 15 20 25
```

The leading space of each number is what spaces the columns. `STEP` counts by other amounts (`FOR K = 10 TO 1 STEP -1`). The other loops:

```basic
WHILE X < 100              DO                         DO WHILE C$ <> "q"
  X = X * 2                  ...                        ...
WEND                       LOOP UNTIL A = B           LOOP
```

`EXIT FOR` and `EXIT DO` leave the innermost loop early. (Do not leave a loop with `GOTO` or `RETURN`: it leaks a bit of the interpreter's stack, and a long-running program notices.)

## Asking questions: INPUT and IF

```basic
INPUT "What is your name"; N$
INPUT "How old are you"; A
PRINT "Hello, "; N$; "."
PRINT "In ten years you will be"; A + 10
IF A >= 18 THEN
  PRINT "You can vote in most places."
ELSE
  PRINT "Not yet."
END IF
```

```text
MEM2:\>basic ask.bas
What is your name? Ada
How old are you? 27
Hello, Ada.
In ten years you will be 37
You can vote in most places.
```

`INPUT "prompt"; X` adds the question mark; a comma instead of the semicolon leaves it out. A bad number prints `Redo from start` and asks again. ESC (or Ctrl-C) at an `INPUT` ends the program. One-line `IF c THEN stmt ELSE stmt` works too, and the block form needs `THEN` as the last thing on its line. Comparisons give -1 for true and 0 for false, and `AND`, `OR` and `NOT` work bit by bit, so `IF A AND B THEN` behaves as you expect for the usual true and false.

## A game: guess the number

Here the line numbers are used, as a reminder that they can be:

```basic
10 REM Guess the number
20 RANDOMIZE 7
30 SECRET = INT(RND * 100) + 1
40 TRIES = 0
50 DO
60   INPUT "Your guess"; G
70   TRIES = TRIES + 1
80   IF G < SECRET THEN
90     PRINT "Higher."
100  ELSEIF G > SECRET THEN
110    PRINT "Lower."
120  END IF
130 LOOP UNTIL G = SECRET
140 PRINT "Got it in"; TRIES; " tries."
```

`RND` gives a number from 0 up to, but not including, 1. `INT(RND * 100) + 1` is a whole number from 1 to 100. `RANDOMIZE 7` seeds the generator with 7, so **every run is the same** (here, the secret is 60). That is useful while you are writing a program, and wrong for the finished game: `RANDOMIZE` with no number seeds from the frame counter.

```text
MEM2:\>basic guess.bas
Your guess? 50
Higher.
Your guess? 75
Lower.
Your guess? 62
Lower.
Your guess? 56
Higher.
Your guess? 59
Higher.
Your guess? 60
Got it in 6 tries.
```

> [!NOTE]
> `RANDOMIZE TIMER` as the first statement seeds with 0, because the timer has not started yet, so the first `RND` is exactly 0. Call `RND` once first, or use `RANDOMIZE` with no argument.

## Routines, arrays and strings

Without `SUB`, a routine is a `GOSUB` target: a block of lines ending in `RETURN`. The arguments and result travel in ordinary (global) variables. A `GOSUB` has to be the last statement on its line.

```basic
10 DIM NAMES$(1 TO 3)
20 NAMES$(1) = "disk": NAMES$(2) = "word": NAMES$(3) = "byte"
30 FOR I = 1 TO 3
40   W$ = NAMES$(I)
50   GOSUB 1000
60 NEXT I
70 PRINT UCASE$(LEFT$("shout", 3)); " "; LEN("hello"); " "; MID$("V32DOS", 2, 2)
80 N = 7
90 SELECT CASE N MOD 3
100 CASE 0
110   PRINT N; " is a multiple of 3"
120 CASE 1, 2
130   PRINT N; " is not"
140 END SELECT
150 END
1000 PRINT W$; " has"; LEN(W$); " letters, backwards: ";
1010 FOR K = LEN(W$) TO 1 STEP -1
1020   PRINT MID$(W$, K, 1);
1030 NEXT K
1040 PRINT
1050 RETURN
```

```text
MEM2:\>basic subs.bas
disk has 4 letters, backwards: ksid
word has 4 letters, backwards: drow
byte has 4 letters, backwards: etyb
SHO  5 32
 7 is not
```

Notes on what was just used:

- `END` on line 150 keeps the program from running on into the routine.
- `DIM NAMES$(1 TO 3)` makes an array of three strings. `DIM A(20)` makes elements 0 to 20. **One dimension only**: for a grid, use `T(ROW * WIDTH + COL)`. Using an array without `DIM` works for a subscript up to 10, which is rarely what you meant; always `DIM`.
- `SELECT CASE` takes values (`CASE 1, 3`), ranges (`CASE 5 TO 9`) and relations (`CASE IS > 10`), for numbers and strings both.
- A program holds at most 512 variables and arrays, 2,048 lines, 160 characters a line.

## When it goes wrong

A mistake stops the program, names the line, and returns you to the prompt:

```text
MEM2:\>basic bad1.bas
before

BASIC error: Division by zero in line 20
MEM2:\>basic bad2.bas
before

BASIC error: Syntax error in line 20
MEM2:\>basic bad3.bas
before

BASIC error: Type mismatch in line 20
MEM2:\>basic nosuch.bas
File not found
```

(`PRINT 10 / 0`, a misspelt `PRNIT`, and `X = 5 + "a"`.) The line number is the program's **own** number, so number the lines of a program you are debugging, or the message cannot say where. Without numbers the message cannot point at the line, and you hunt.

**Ctrl-C** stops a running program between two lines (`BASIC error: Break in line N`). A loop written all on one line (`FOR ... : NEXT` with no line break) cannot be stopped until it finishes. The full list of messages is in the reference.

## Programs are files

`HELLO.BAS` is a text file like any other, so everything you know about files works on it:

```text
MEM2:\>type hello.bas
REM The first program
PRINT "Hello, world!"
PRINT "2 + 3 ="; 2 + 3
```

`COPY` makes a backup, `DIR *.BAS` lists your programs, `FIND` searches them ([chapter 6](06-redirection-pipes-and-filters.md)), and you can write one with `ECHO` and `>>` from a batch file. A program can be at most 256 KB. Three examples ship with V32DOS: `GORILLA.BAS`, `NIBBLES.BAS` and `SHAKEOUT.BAS` (a checklist of the language that prints `ok` for every feature). They are in the `examples/` directory of the source, and on `B:\EXAMPLES\BAS` when V32BIOS is installed ([chapter 30](README.md#reading-order)); `COPY` them to the card, or put them there from your computer with `v32mem insert`. A speed warning: the interpreter reads each line from its text every time, so expect about 1,000 to 1,500 simple lines a second; keep the inside of a loop short and without comments.

## Try it

1. **Everyone.** Type in `HELLO.BAS` and run it. Change the greeting. Run it again.
2. **Newcomers.** Write a program that asks for a number and prints its table (`N * 1` to `N * 10`).
3. **Programmers.** Make `GUESS.BAS` stop after eight guesses and say what the secret was. Which loop statement helps?
4. **Programmers.** Write `REVERSE.BAS`: ask for a word, print it backwards (the routine above shows how).
5. **Students.** Work out `PRINT 7 \ 2`, `PRINT 7 MOD 2`, `PRINT 7 / 2` and `PRINT 17 \ 5 * 2` before you run them (put each in a file). In QBasic the last one gives 1; why does it give a different answer here?
6. **Advanced.** Run `BASIC SHAKEOUT.BAS` (copy it to the card first). Find a line of it that tests something you did not know the language had.

Next: [BASIC: graphics and sound](17-basic-graphics-and-sound.md).

---

← [15. RAM disks and host disks](15-ram-disks-and-host-disks.md) · [Index](README.md) · [17. BASIC: graphics and sound](17-basic-graphics-and-sound.md) →
