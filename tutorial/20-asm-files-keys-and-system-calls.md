# 20. ASM: files, keys and the system calls

**Readers:** programmers and students who have written [chapter 19](19-asm-your-first-command.md)'s `HELLO` and `SAY`. This chapter makes the commands do real work: read a file, wait for a key, report a failure to a batch file, and live in a pipe.

Everything here is the pattern of chapter 19 with different members of the API table. If a call is not clear, go back to [Calling the system](19-asm-your-first-command.md#calling-the-system).

## Contents

- [The call pattern, once more](#the-call-pattern-once-more)
- [A file: CAT](#a-file-cat)
- [Failing properly](#failing-properly)
- [CAT in a pipe and in a batch file](#cat-in-a-pipe-and-in-a-batch-file)
- [The keyboard](#the-keyboard)
- [What else is in the table](#what-else-is-in-the-table)
- [Habits that save time](#habits-that-save-time)
- [Try it](#try-it)

## The call pattern, once more

Every call in this chapter is the same shape:

1. reserve room for the arguments: `isub SP, n`;
2. put each argument at `[SP]`, `[SP+1]`, ...;
3. fetch the function: `mov R1, [_os]`, `iadd R1, os_name`, `mov R1, [R1]`;
4. `call R1`; the result is in `R0`;
5. after the last call, `iadd SP, n`.

Registers other than `SP` and `BP` do not survive a call, so anything you need afterwards goes into a labelled word of memory (`_h:` `integer 0`).

There are two instructions that compare and one that jumps on the result: `ilt R0, 0` makes `R0` a 1 if it was below 0 and a 0 if not, and `jt R0, label` jumps when `R0` is not 0. (`jf` jumps when it is 0, `jmp` always; there are the other comparisons, `ieq ine igt ige ilt ile`.) The whole instruction list is in the assembler's `opnames` table: `HLT WAIT JMP CALL RET JT JF IEQ INE IGT IGE ILT ILE ... MOV LEA PUSH POP ... IADD ISUB IMUL IDIV IMOD ...`, with `F`-versions of the arithmetic for floating point.

## A file: CAT

The file API takes four calls. `os->fopen(name, 0)` opens for reading (a 1 for the second argument writes) and returns a **handle**, or a negative number when it cannot; `os->fgetc(h)` gives the next character, or a negative number at the end; `os->fclose(h)` closes. This program shows the file named after the command:

```text
; CAT.ASM -- show a file:  CAT name
_main:
    isub SP, 2
    mov  R1, [_os]          ; h = os->fopen(os->args, 0)
    iadd R1, os_args
    mov  R2, [R1]
    mov  [SP], R2
    mov  R2, 0
    mov  [SP+1], R2
    mov  R1, [_os]
    iadd R1, os_fopen
    mov  R1, [R1]
    call R1
    mov  [_h], R0
    ilt  R0, 0              ; negative: it did not open
    jt   R0, _fail
_next:
    mov  R2, [_h]           ; c = os->fgetc(h)
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_fgetc
    mov  R1, [R1]
    call R1
    mov  [_c], R0
    ilt  R0, 0              ; negative: the end of the file
    jt   R0, _done
    mov  R2, [_c]           ; os->putc(c)
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putc
    mov  R1, [R1]
    call R1
    jmp  _next
_done:
    mov  R2, [_h]           ; os->fclose(h)
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_fclose
    mov  R1, [R1]
    call R1
    iadd SP, 2
    ret
_fail:
    ...                     ; see the next section

_h:
    integer 0
_c:
    integer 0
```

Read the loop as the BASIC `DO ... LOOP`: `_next:` is the top; the two tests are `IF c < 0 THEN GOTO done` and `IF h < 0 THEN GOTO fail`; `jmp _next` is the `LOOP`.

Assembled and run on the BASIC program of chapter 16:

```text
MEM2:\>asm cat.asm
88 words, 10 code and 7 data relocations -> cat.COM
MEM2:\>cat hello.bas
REM The first program
PRINT "Hello, world!"
PRINT "2 + 3 ="; 2 + 3
```

The file is read a **character** at a time, whatever the volume: the same program works on word-addressed and byte-addressed volumes, because `fgetc` hides the difference.

## Failing properly

A command that cannot do its job should say why and **fail**, so that the next command in a batch file can tell. Two more calls:

- `os->print_error()` says, in words, why the last file call failed. It takes no argument.
- `os->set_errorlevel(n)` sets the exit status that `IF ERRORLEVEL` sees; 0 is success. The system itself sets it to 1 when a command prints an error through `print_error`, so the call is already counted as a failure; `set_errorlevel(1)` makes that explicit and lets you choose other numbers (`ECHO %ERRORLEVEL%` shows the value).

```text
_fail:
    mov  R1, [_os]          ; os->print_error()
    iadd R1, os_print_error
    mov  R1, [R1]
    call R1
    mov  R2, 1              ; os->set_errorlevel(1)
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_set_errorlevel
    mov  R1, [R1]
    call R1
    iadd SP, 2
    ret
```

and the result, from a batch file:

```text
MEM2:\>type chk.bat
@echo off
cat %1
if errorlevel 1 echo [that failed]
MEM2:\>chk nosuch.txt
File not found
[that failed]
MEM2:\>chk hello.bas
REM The first program
PRINT "Hello, world!"
PRINT "2 + 3 ="; 2 + 3
```

(`IF ERRORLEVEL` works only inside a batch file, [chapter 8](08-batch-files.md). The batch file was written from the prompt with `echo cat %%1 >> chk.bat`: the doubled percent sign keeps the prompt from expanding `%1` to nothing before the line reaches the file.)

## CAT in a pipe and in a batch file

`os->putc` writes to the standard output, which is the screen unless the command is redirected. A program that only uses `putc` and `puts` therefore works with `>` and `|` without knowing it:

```text
MEM2:\>cat table.bas > copy.txt
MEM2:\>dir copy.txt
COPY.TXT                   98 bytes
MEM2:\>cat table.bas | sort
    PRINT I * J;
  FOR J = 1 TO 5
  NEXT J
  PRINT
' A multiplication table
FOR I = 1 TO 5
NEXT I
```

`CAT` made `COPY.TXT`, exactly the 98 bytes of `TABLE.BAS`, and fed `SORT` ([chapter 6](06-redirection-pipes-and-filters.md)); the sorted lines are sorted by character code, so the indented lines come first. You wrote a **filter source** with no pipe code at all. A program of your own that reads its input is the other half of a filter; `FIND` and `SORT` (`mod/find.c`, `mod/sort.c`) are C examples to read.

## The keyboard

Five calls cover the keyboard:

| call | does |
|---|---|
| `os->getkey()` | waits for a key and returns it |
| `os->keyhit()` | returns a key if one is waiting, **else -1**, and never waits (a game polls with this) |
| `os->getline(buf, max)` | reads and echoes a line, with backspace editing, into `buf` (at most `max` characters) |
| `os->ticks()` | counts frames, 60 a second |
| `os->frame()` | shows the screen and waits for the next frame |

A plain key comes back as its character code. The others have **codes**, which the assembler knows as constants (`DOS_KEY_UP` and so on):

| key | code |
|---|---|
| Up, Down, Left, Right | 1, 2, 3, 4 |
| Backspace, Tab, Enter | 8, 9, 13 |
| F1 to F12 | 14 to 25 |
| Esc | 27 |
| Delete | 127 |

A one-key program (the file is `KEYCODE.ASM`; it has the same shape as `SAY`, with `os_getkey` in place of `os_args`):

```text
MEM2:\>asm keycode.asm
76 words, 6 code and 5 data relocations -> keycode.COM
MEM2:\>keycode
Press a key: code 97
MEM2:\>keycode
Press a key: code 3
MEM2:\>keycode
Press a key: code 27
MEM2:\>keycode
Press a key: code 14
```

The keys pressed were `a`, Left, Esc and F1. `KEYS.COM` (`mod/keys.c`) is the same idea as a finished command.

> [!NOTE]
> **Programmers:** a call with no arguments needs no `isub SP`. A call that returns nothing (`puts`, `fclose`) leaves `R0` unspecified: never read `R0` after one.

## What else is in the table

The table has 118 members, and the assembler knows each one as `os_<name>`. Without going through them all ([chapter 21](21-modules-and-the-system-api.md) does), here is the family you now know how to use:

| family | members |
|---|---|
| output | `puts`, `putc`, `putd`, `cls`, `flush` |
| input | `getkey`, `keyhit`, `getline`, `getkey_tty` (a key of the keyboard itself, even when the input is redirected) |
| files | `fopen`, `fgetc`, `fputc`, `fclose`, `fsize`, `exists`, `print_error`, `last_error` |
| directories | `mkdir`, `rmdir`, `rename`, `find`, `delete` |
| memory | `malloc`, `free` (sizes in words) |
| the screen | `term_goto`, `term_attr`, `term_set`, `term_get`, `term_text`, `term_fill`, `term_color`, `term_paper` |
| the system | `args` and `version` (data, not functions), `drive` (the current device), `set_errorlevel`, `exec` (run a command line), `ticks`, `frame` |

(Every one is named and described in `mod/dosapi.h`.) To write a file you open with the second argument 1 and call `os->fputc(h, c)` for each character. A copy of CAT that writes to another file is the exercise at the end.

## Habits that save time

- **Write the C first.** Assembly is easier to get right when you have the short C version in front of you (chapter 21): each C line becomes the four-line call pattern. A C compiler on the console (chapter 22) writes this assembly for you, and you can read what it wrote (`CC -S`).
- **Keep the arguments in the right slots.** `[SP]` is the first, `[SP+1]` the second. A wrong order shows as a wrong result, not an error.
- **Do not trust a register after a call.** This is the one that bites everyone once.
- **Test the failure path.** The most-used path of a command is the one where the file is not there.
- **Keep the stack tidy.** What `isub SP, n` took, `iadd SP, n` gives back before `ret`.

## Try it

1. **Everyone.** Assemble and run `CAT`; run it on a file that is not there; then in a batch file with `IF ERRORLEVEL`.
2. **Programmers.** Make `CAT` print a line count at the end (a counter in memory, incremented when the character is 10, shown with `putd`).
3. **Programmers.** Write `WRITEIT.ASM`: `os->fopen` a file for writing (second argument 1), `fputc` the characters of a short string, `fclose`; then `TYPE` the result.
4. **Programmers.** Make `COPYIT.ASM`: copy the file named first on the command line to the name given second. (The tail is one string: you must find the space yourself.)
5. **Students.** Make `KEYCODE` repeat until Esc (code 27). Which instructions do you need that the chapter did not show?
6. **Students.** Why does `CAT` print a file correctly on a byte-addressed volume without being changed? Which of the calls does the work?
7. **Advanced.** Time `CAT` on a 20,000-character file with `os->ticks` before and after. How many characters a second is it?

Next: [modules and the system API](21-modules-and-the-system-api.md).

---

← [19. ASM: your first command](19-asm-your-first-command.md) · [Index](README.md) · [21. Modules and the system API](21-modules-and-the-system-api.md) →
