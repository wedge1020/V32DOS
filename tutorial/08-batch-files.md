# 8. Batch files

**Readers:** newcomers (the first half), system builders and programmers (all of it: `AUTOEXEC.BAT` is a batch file, and so is every small tool you will write before you reach for C).

A **batch file** is a text file of commands that the shell runs one after another, as if you had typed them. It is the first kind of program you write on V32DOS, and it is enough for a surprising amount: a greeting, a backup, a menu, a loop over files. Chapter 7 showed how to write one with `EDIT`; this chapter is what goes in it.

In the examples a batch file is shown with `type`, then its use. To keep the captures short they were made with `echo ... > file`; you will normally use `EDIT`.

## Contents

- [The first batch file](#the-first-batch-file)
- [Arguments: %1 to %9](#arguments-1-to-9)
- [Quiet: @ and ECHO OFF](#quiet--and-echo-off)
- [Variables](#variables)
- [Deciding: IF](#deciding-if)
- [Jumping: GOTO and labels](#jumping-goto-and-labels)
- [Subroutines: CALL :label](#subroutines-call-label)
- [Repeating: FOR](#repeating-for)
- [Exit status](#exit-status)
- [Asking the person](#asking-the-person)
- [Putting it together: three small scripts](#putting-it-together-three-small-scripts)
- [Limits](#limits)
- [Try it](#try-it)

## The first batch file

```text
MEM2:\>type hi.bat
@echo off
echo Hello, %1!
if "%1"=="" echo (no name was given)
MEM2:\>hi Ada
Hello, Ada!
```

That is a whole program. Its name is `HI.BAT`; typing `hi` finds it (the shell tries `HI.COM`, then `HI.BAT`), reads it a line at a time, and runs each line. The word after `hi` is available inside as `%1`.

Each line is **expanded** (the `%` words are replaced), shown (unless echo is off, see below), and run as if typed. A batch file can call another, up to eight deep.

## Arguments: %1 to %9

Whatever you type after the file's name is split at blanks into **arguments**:

| word | is replaced by |
|---|---|
| `%0` | the name the file was run by |
| `%1` to `%9` | the first to the ninth argument |
| `%*` | all of them |

With no argument given, `%1` is empty:

```text
MEM2:\>hi
Hello, !
(no name was given)
```

The `IF` line caught it. `SHIFT` moves the arguments down (`%2` becomes `%1`), which is how a script goes through any number of them.

## Quiet: @ and ECHO OFF

By default the shell prints each line before it runs it. For a tool that is just noise, so the first line of most batch files is `@echo off`: the `@` keeps that line itself from being shown, and `echo off` stops the rest. A script with no `echo off` shows its working, which can be useful when you are fixing it:

```text
MEM2:\>count
for /l %i in (1,1,3) do echo Count %i
Count 1
Count 2
Count 3
```

The first line printed is the shell's echo of the command; the rest is its output. Put `@echo off` first and only the three `Count` lines would appear. `ECHO.` prints a blank line, and `ECHO ON` turns echoing back on.

## Variables

`SET NAME=value` stores a text under a name. `%NAME%` brings it back, anywhere on a line, in a batch file and at the prompt:

```text
MEM2:\>set COLOR=blue
MEM2:\>set
WHO=world
COLOR=blue
MEM2:\>echo %COLOR% sky
blue sky
```

`SET` alone lists them all. `SET NAME=` with nothing after the `=` removes one. The limits are 64 variables and names of up to 31 letters, and names are made upper case. `%PATH%`, `%CD%` (the current directory as the prompt shows it) and `%ERRORLEVEL%` are always there.

A literal percent sign is written `%%`.

## Deciding: IF

`IF` runs a command only if a test is true:

| form | true when |
|---|---|
| `IF EXIST file cmd` | the file exists (a file; a directory name is not seen) |
| `IF "%1"=="x" cmd` | the two words are equal; **case counts** (use `IF /I` to ignore it) |
| `IF ERRORLEVEL n cmd` | the last command's exit status is *n or more* |
| `IF NOT ...` | the opposite of any of them |

The quotes around `%1` matter: when `%1` is empty, `if %1==x` would lose a word and be an error, but `if "%1"=="x"` is `if ""=="x"`, which is fine. This is the usual way to test for a missing argument:

```text
if "%1"=="" goto usage
```

## Jumping: GOTO and labels

A line starting with a colon is a **label**. `GOTO name` continues from there:

```text
MEM2:\>type chk.bat
@echo off
if exist fruit.txt goto yes
echo no fruit
goto :eof
:yes
echo found the fruit
MEM2:\>chk
no fruit
MEM2:\>echo apple > fruit.txt
MEM2:\>chk
found the fruit
```

`GOTO :EOF` ends the file. Without it, the script would run on from `echo no fruit` into the `:yes` section, since a label does not stop anything; it is only a place to jump to. A `GOTO` that goes back makes a loop, and ESC stops one.

## Subroutines: CALL :label

`CALL :label args` runs from the label as a **subroutine**, with its own `%1` to `%9`. When it reaches `GOTO :EOF` or the end of the file, it returns to the line after the `CALL`:

```text
MEM2:\>type top.bat
@echo off
set WHO=world
call :greet %WHO%
goto :eof
:greet
echo Greetings, %1.
MEM2:\>top
Greetings, world.
```

Variables are shared between the caller and the subroutine, and each call uses one of the eight nesting levels. `CALL name args` with no colon runs another batch file and comes back.

## Repeating: FOR

`FOR` runs a command once for each item in a list. In a batch file the variable is written with **two** percent signs:

```text
@echo off
for %%f in (a.txt b.txt c.txt) do type %%f
```

A name with a wildcard in the list stands for every file that matches (up to 32):

```text
for %%f in (*.TXT M:\DOC\*.BAK) do type %%f
```

and `FOR /L` counts:

```text
for /l %%i in (1,1,5) do echo Line %%i
```

`(1,1,5)` is *start, step, end*. A negative step counts down. Typed at the prompt, `FOR` uses one `%`: `for %i in (A B) do echo %i`.

## Exit status

A command that fails sets the **exit status** (also called the error level) to 1 and a command that works leaves it at 0. `IF ERRORLEVEL 1` is true if the status is 1 or more:

```text
MEM2:\>type ok.bat
@echo off
copy %1 %2
if errorlevel 1 echo the copy failed
MEM2:\>ok nosuch.txt x.txt
File not found
the copy failed
```

`DIR` sets the status to 1 when it finds nothing, `FIND` when no line matched (2 for a bad call), and `SETUP` and any program module can set it, so a script can ask "did it work?" of almost anything.

## Asking the person

`PAUSE` prints "Press any key to continue . . ." and waits. `SET /P NAME=prompt` prints the prompt and reads a line into a variable, which is how a script asks a question:

```text
@echo off
set /p NAME=What is your name?
echo Hello, %NAME%!
pause
```

## Putting it together: three small scripts

**A backup.** Copies a directory's files into a `BACKUP` directory:

```text
@echo off
if "%1"=="" goto usage
md backup
copy %1\*.* backup
goto :eof
:usage
echo usage: BACKUP directory
```

Run with no argument it prints the usage line; run with `work` it copies the files, listing each. On a second run `MD` says `File already exists` and the script carries on, which is harmless. Two things to know that a script cannot paper over: `IF EXIST` tests for **files** (`if exist work\a.txt` works; `if exist work` does not see a directory), and a `COPY` of a pattern that matches nothing says `0 file(s) copied` but is not an error, so it leaves the exit status at 0.

**A menu.** `SET /P` and `IF /I` make a text menu:

```text
@echo off
:menu
echo.
echo   1 = list the files
echo   2 = show the free space
echo   Q = quit
set /p CHOICE=Which one?
if "%CHOICE%"=="1" dir /w
if "%CHOICE%"=="2" free
if /i "%CHOICE%"=="Q" goto :eof
goto menu
```

**Counting files.** A pipeline in a script, with the temporary file kept on the RAM disk:

```text
@echo off
set TEMP=R:\
dir *.TXT | find /c "TXT"
```

> [!NOTE]
> The scripts above are shown as you would type them; if you test them, run each with `type` first to be sure the file is what you meant. A typo in a batch file is one of the commonest mistakes at a prompt, and `type` shows it.

## Limits

- 64 variables, names up to 31 characters.
- Batch files can call each other **eight** levels deep (`CALL :label` uses one too).
- A `FOR` over a wildcard sees at most 32 files; `FOR /L` runs at most 100,000 times.
- There are no arrays, no arithmetic and no string functions. For those, the next step is BASIC (chapter 16).

## Try it

1. **Newcomers.** Write `GREET.BAT` that prints `Hello, ` and the first argument, or `Hello, stranger` if there is none.
2. **Newcomers.** Write a script that makes a directory called by its first argument, goes into it and makes a file `README.TXT`. What happens if you run it twice?
3. **System builders.** Write `LL.BAT` that does `DIR /W %1`, and put it in `MEM2:\DOS`. Is `ll` now a command from everywhere? Why? (Look at `PATH`.)
4. **Programmers.** Use `FOR` with a wildcard to print the first line of every `.TXT` file (hint: `FIND /N "" file` prints numbered lines; filter for `[1]`).
5. **Advanced.** `CALL :label` uses one of the eight nesting levels and so does `CALL file`. Write a recursive subroutine that counts down from 10 using `GOTO` instead, and explain why that does not run out of levels.

Next, [part III](09-config-sys.md) turns from using the system to **configuring** it: `CONFIG.SYS`.

---

← [7. Writing text with EDIT](07-writing-text-with-edit.md) · [Index](README.md) · [9. CONFIG.SYS](09-config-sys.md) →
