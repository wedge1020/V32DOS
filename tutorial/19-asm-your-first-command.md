# 19. ASM: your first command

**Readers:** programmers and students. No assembly experience is assumed, but you should be comfortable with a text editor and the prompt ([chapters 4 and 7](04-the-prompt-drives-and-files.md)), and with the idea of a variable and a loop ([chapter 16](16-basic-a-first-program.md)).

V32DOS can assemble a program and run it **on the console**, with no computer in between: `ASM` turns assembly text into a program file, and the file is a command like `DIR`. This chapter writes two commands in the assembly language of the Vircon32 and shows every step.

## Contents

- [What ASM makes](#what-asm-makes)
- [Assemble and run](#assemble-and-run)
- [Reading HELLO.ASM](#reading-helloasm)
- [Calling the system](#calling-the-system)
- [A second command: SAY](#a-second-command-say)
- [When the assembler says no](#when-the-assembler-says-no)
- [Options worth knowing](#options-worth-knowing)
- [Try it](#try-it)

## What ASM makes

`ASM.COM` is an assembler that makes **modules**: the files V32DOS loads and runs, which have the extension `.COM` (programs) or `.SYS` (drivers). A module is a small file with the code, its data, and two lists that say which words of it are addresses, so that the system can load it anywhere in memory and patch them. You do not write those lists; the assembler does.

What a program needs is a label called `_main`, the code under it, and a `ret` at the end. The system calls `_main`, and when it returns, you are back at the prompt.

(Separately, the cartridge carries `V32AS.COM`, the full assembler of the toolchain, for everything `ASM` does not do: macros and `%include`, listings, objects, symbol files. This chapter uses `ASM`; [chapter 22](README.md#reading-order) has more on the two.)

## Assemble and run

The file `HELLO.ASM` is in the `examples/` directory of the source ([chapter 16](16-basic-a-first-program.md#programs-are-files) said how to get a file onto the card; `v32mem insert` was used here). Then:

```text
MEM2:\>asm hello.asm
95 words, 7 code and 4 data relocations -> hello.COM
MEM2:\>dir hello.*

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\

HELLO.ASM               1,462 bytes
HELLO.BAS                  67 bytes
HELLO.COM                 460 bytes

     3 file(s) 1,989 bytes
     0 dir(s)
     362,165 bytes free
MEM2:\>hello
Hello from assembly! Counting down: 5 4 3 2 1
```

That is the whole cycle: **edit, `ASM`, run.** `HELLO.COM` is now a command on the current directory, as good as any other. Anywhere on the path it would be found like `DIR` ([chapter 10](10-autoexec-bat-and-the-path.md)); copy it to `MEM2:\DOS` and `hello` works from every directory.

The message `95 words, 7 code and 4 data relocations` says the program is 95 words long and has 11 places where an address had to be recorded for the loader.

## Reading HELLO.ASM

Here is the program in full, with a few words on each part:

```text
; HELLO.ASM -- a V32DOS program written in assembly.
_main:
    isub SP, 1              ; room for one argument
    mov  R2, _greeting
    mov  [SP], R2           ; os->puts(greeting)
    mov  R1, [_os]
    iadd R1, os_puts
    mov  R1, [R1]
    call R1
_loop:
    mov  R2, [_count]       ; os->putd(count)
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putd
    mov  R1, [R1]
    call R1
    mov  R2, ' '            ; os->putc(' ')
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putc
    mov  R1, [R1]
    call R1
    mov  R2, [_count]       ; count = count - 1, again while it is above 0
    isub R2, 1
    mov  [_count], R2
    igt  R2, 0
    jt   R2, _loop
    mov  R2, '\n'           ; os->putc('\n')
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putc
    mov  R1, [R1]
    call R1
    iadd SP, 1
    ret

_count:
    integer 5
_greeting:
    string "Hello from assembly! Counting down: "
```

**The language.**

- One instruction a line: a name (`mov`, `iadd`, `call`), then its **operands**, separated by commas. A semicolon starts a comment.
- A **label** is a name with a colon: `_main:`, `_loop:`, `_count:`. It stands for the address of what follows. Labels in this tutorial start with an underscore.
- **Registers** hold values: `R0`, `R1`, `R2`... and `SP`, the stack pointer, which holds the address of the top of the stack. A register is a word of 32 bits.
- Square brackets mean **the memory at that address**. `mov R2, [_count]` loads the word stored at `_count` into `R2`; `mov [_count], R2` stores it back. Without brackets, `mov R2, _greeting` loads the *address* itself.
- `integer 5` puts the number 5 in a word here; `string "..."` puts the characters of a string, one to a word, followed by a zero. They are **data**: the labels in front of them are how the code finds them.
- The words are 32-bit and the **memory is addressed in words**, not bytes, as everywhere on this console.

**The instructions used.**

| instruction | does |
|---|---|
| `mov dst, src` | copy `src` to `dst` |
| `iadd R, n` · `isub R, n` | add or subtract a whole number (the `i` is for integer) |
| `igt R, n` | compare: `R` becomes 1 if `R` is greater than `n`, 0 if not |
| `jt R, label` | **jump if true**: go to `label` when `R` is not 0 |
| `call R` | call the routine whose address is in `R` |
| `ret` | return to whoever called us |

The countdown loop is the same loop as in BASIC: reduce the count, test it, go back. `igt` and `jt` are the `IF count > 0 THEN GOTO loop`, in two steps: first a comparison that leaves a 1 or a 0 in a register, then a jump on that register.

## Calling the system

A program is useless if it cannot print, and the console has no BIOS call for it, so V32DOS gives each program a **table of functions**, the *API table*. The word `_os` holds its address. Each member of the table has a name starting `os_`, and that name, as the assembler knows it, is the member's **offset** in the table:

```text
    mov  R1, [_os]          ; R1 = the address of the table
    iadd R1, os_puts        ; R1 = the address of the puts member
    mov  R1, [R1]           ; R1 = what is there: the function
    call R1                 ; call it
```

Those four lines are `os->puts(...)` in C, and every call in the program is the same four. The **arguments** go on the stack before the call: `isub SP, 1` reserves a word at the top, and `mov [SP], R2` puts the argument in it (a second argument would go at `[SP+1]`). The **result** comes back in `R0`. When you are done, `iadd SP, 1` gives the room back.

Three rules follow from this:

1. **A call destroys the registers.** Apart from `SP` and `BP`, a call does not preserve them. That is why `_count` lives in memory and is loaded again after each call, not kept in a register.
2. **Strings are in memory, and a function takes their address.** `mov R2, _greeting` is that address.
3. The names are not a secret: there are 118 members (`os_puts`, `os_putc`, `os_putd`, `os_args`, `os_fopen`, `os_fgetc`, `os_cls`, `os_malloc`...). They are listed in `mod/dosapi.h`, and [chapter 21](README.md#reading-order) is about them.

## A second command: SAY

This one prints whatever you typed after its name. The system keeps that text, the **command tail**, in the API table as a member called `os_args`. It is not a function, but a pointer to the string, so it is loaded with the first two lines of the call pattern, and not called:

```text
; SAY.ASM -- print what was typed after the command name.
_main:
    isub SP, 1
    mov  R2, _head
    mov  [SP], R2           ; os->puts("You typed: ")
    mov  R1, [_os]
    iadd R1, os_puts
    mov  R1, [R1]
    call R1
    mov  R1, [_os]          ; os->args is a pointer to the rest of the line
    iadd R1, os_args
    mov  R2, [R1]
    mov  [SP], R2           ; os->puts(os->args)
    mov  R1, [_os]
    iadd R1, os_puts
    mov  R1, [R1]
    call R1
    mov  R2, '\n'           ; os->putc('\n')
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putc
    mov  R1, [R1]
    call R1
    iadd SP, 1
    ret

_head:
    string "You typed: "
```

```text
MEM2:\>asm say.asm
53 words, 3 code and 4 data relocations -> say.COM
MEM2:\>say hello there
You typed: hello there
MEM2:\>say
You typed:
MEM2:\>say   a  b   c
You typed: a  b   c
```

Notice what the system did with the spaces: those before the first word are removed, and the ones inside the tail are kept exactly. The program receives the line as it was typed.

## When the assembler says no

A typing mistake in an instruction name (here `igt` became `igtt`) is reported with the file and line, and **nothing is written**:

```text
MEM2:\>asm badasm.asm
badasm.asm(37): error: unknown identifier 'igtt'
1 error(s); nothing written.
MEM2:\>dir badasm.*
...
BADASM.ASM              1,462 bytes
     1 file(s) 1,462 bytes
```

A failure sets the errorlevel to 1 and leaves no `.COM` behind, so a batch file can test it (`IF ERRORLEVEL 1`, [chapter 8](08-batch-files.md)) and a broken build never leaves a stale program that looks fresh. Exercise 4 below has you break a program in other ways, to see the other messages.

## Options worth knowing

`ASM` with no file prints its usage:

```text
MEM2:\>asm
ASM: the Vircon32 assembler.  ASM [options] file.asm [more.asm ...]
  -p  program module (.COM, the default)   -d  driver module (.SYS)
  -c  cartridge VBIN   -b  BIOS VBIN   -o FILE  output   -a N  API version   -l
 labels
A module needs  _main:  ...  ret ;  see examples\HELLO.ASM and docs\MODULES.md.
```

- **`-o FILE`** chooses the name: `asm -o hi.com myhello.asm` made a command `HI`, a copy of the program with the greeting and the count changed:

  ```text
  MEM2:\>asm -o hi.com myhello.asm
  91 words, 7 code and 4 data relocations -> hi.com
  MEM2:\>hi
  Hi from my copy! Counting down: 9 8 7 6 5 4 3 2 1
  ```

- **`-l`** lists the labels and the addresses they got:

  ```text
  MEM2:\>asm -l hello.asm
  _main  0x20000006
  _greeting  0x2000003A
  _loop  0x20000011
  _count  0x20000039
  95 words, 7 code and 4 data relocations -> hello.COM
  ```

  (The addresses are where the module is *assembled* to sit; the loader moves it, which is what the relocations are for. Even so, the differences are real: `_loop` is 11 words past `_main`, and the data come after the code.)
- **`-d`** makes a **driver** (`.SYS`) instead of a program, for a `DEVICE=` line ([chapter 9](09-config-sys.md)); `-c` and `-b` make a cartridge or BIOS image, which belongs to the later chapters on building.

> [!NOTE]
> **Advanced:** ASM is a separate assembler of about 2,500 lines, not the toolchain's `v32as`, and it was made to run inside the 524,288-word limit of a module. It is tested to produce, for the same input, **byte-identical** files to the host pipeline (39 cases are compared). It does not have `v32as`'s macros, `%include`, listings or debug files; `V32AS.COM`, on the cartridge, does.

## Try it

1. **Everyone.** Assemble and run `HELLO.ASM`. Change the 5 in `_count` to 12 and the string to your own, assemble to `-o MINE.COM`, and run it.
2. **Programmers.** Make the program count **up** from 1 to 5 instead. What has to change: the instruction that reduces the count, the test, or both?
3. **Programmers.** Write `SAY2.ASM` that prints the command tail twice. How little can you add to `SAY.ASM`?
4. **Programmers.** Introduce one typing mistake in `HELLO.ASM` at a time (a bad name, a missing `_main`, an undefined label) and read each message. Which is the clearest?
5. **Students.** `HELLO.COM` is 460 bytes for a 95-word program. Add up where the difference might be (the header, the relocation lists) using what the chapter has said, then check with `-l`: how many words are code and how many data?
6. **Students.** Why does the program keep `_count` in memory and not in a register? Rewrite it so the count stays in a register and see what breaks.
7. **Advanced.** Find a member of the API table, in `mod/dosapi.h`, that takes two arguments. Where does the second one go?

Next: [assembly with files, keys and the system calls](20-asm-files-keys-and-system-calls.md).

---

← [18. A BASIC game](18-a-basic-game.md) · [Index](README.md) · [20. ASM: files, keys and the system calls](20-asm-files-keys-and-system-calls.md) →
