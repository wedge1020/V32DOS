# 25. Labs

**Readers:** students and teachers. Five exercises, graded from "read what is on the card" to "break a volume and repair it". Each has a goal, the steps, and an **answer** you can check against; every answer was produced by running it. They use what chapters [19](19-asm-your-first-command.md) to [24](24-how-v32dos-works.md) described.

Do them in order. A lab is done when your result matches the answer, not when you have read the answer.

## Contents

- [What you need](#what-you-need)
- [Lab 1: read a card by hand](#lab-1-read-a-card-by-hand)
- [Lab 2: write a filter](#lab-2-write-a-filter)
- [Lab 3: add a command without touching the system](#lab-3-add-a-command-without-touching-the-system)
- [Lab 4: port a program](#lab-4-port-a-program)
- [Lab 5: break a volume and repair it](#lab-5-break-a-volume-and-repair-it)
- [Where next](#where-next)

## What you need

- A running V32DOS on a card with `MEM2:` byte-addressed, so that `CC` can write ([chapter 22](22-cc-compiling-c-on-the-console.md)); labs 2 to 5 use it.
- For labs 1 and 5, the host tools `v32mem` and Python 3, and a scratch card file. Make one the way [chapter 14](14-byte-addressing-and-spacesave.md) did, or from nothing:

```text
python3 -c 'open("lab.memc","wb").write(b"V32-MEMC"+bytes(1048576))'
v32mem format lab.memc
```

A **card file** is an 8-byte header (`V32-MEMC`), then the 1,048,576 bytes of the card, which are 262,144 little-endian 32-bit words.

## Lab 1: read a card by hand

**Goal.** Find a file on a V32DFS volume without any V32DOS tool, using only the layout of [chapter 24](24-how-v32dos-works.md#the-card-v32dfs).

**Steps.**

1. Put one small file on `lab.memc`:

```text
printf 'Hello\n' > hi.txt
v32mem insert lab.memc hi.txt '\HI.TXT'
```

2. Save this as `readcard.py`. It follows the table of chapter 24: 20 words of signature, the magic and version, then 192 entries of 65 words (a path in the first 63, then the start and the size):

```python
# readcard.py -- read a V32DOS word-addressed card by hand:  python3 readcard.py CARD.memc
import struct, sys
raw = open(sys.argv[1], 'rb').read()[8:]                   # 8 bytes of file header, then 32-bit words
w = struct.unpack('<%dI' % (len(raw) // 4), raw)
print('signature:', ''.join(chr(x) for x in w[:20] if x))
print('magic    : 0x%08X  version %d' % (w[20], w[21]))
for n in range(192):
    e = w[24 + 65 * n : 24 + 65 * (n + 1)]
    if e[0] == 0:                                          # an empty path: a free entry
        continue
    path = ''.join(chr(x) for x in e[:63] if x)
    start, size = e[63], e[64]
    if size >= 1 << 31:                                    # size -1: a directory
        print('entry %3d: %-12s <DIR>' % (n, path))
        continue
    print('entry %3d: %-12s start %6d  size %d' % (n, path, start, size))
    if size > 0:
        print('           data:', repr(''.join(chr(x) for x in w[start:start + size])))
```

3. Run it. Then add a file in a directory and run it again:

```text
printf 'second file\n' > two.txt
v32mem insert lab.memc two.txt '\SUB\TWO.TXT'
```

**Answer.** After step 1:

```text
signature: V32DOS DISK V1
magic    : 0x56334446  version 1
entry   0: \HI.TXT      start  12504  size 6
           data: 'Hello\n'
```

The magic is the four characters of the format name as one number. The first file starts at word **12,504**, exactly 24 + 192 × 65: the directory is a fixed size and the files follow it. Its size, 6, is in **words**: five letters and the line end, one per word.

After step 3:

```text
entry   0: \HI.TXT      start  12504  size 6
           data: 'Hello\n'
entry   1: \SUB         <DIR>
entry   2: \SUB\TWO.TXT start  12510  size 12
           data: 'second file\n'
```

Three things to see. `SUB` was **created for you** (inserting a file makes every directory it lives in), and takes an entry of its own with a size of -1, shown here as a number above 2^31 until the script turns it into `<DIR>`. The second file starts at 12,510, immediately after the first (12,504 + 6): files are packed. And the **path in a directory entry is the whole path**, not a name inside a directory: there is no tree on the card, only a flat list of full paths.

**Going on.** Why can the layout hold only 192 entries? Which words would you change to make a file bigger? (Answer for the second: its **size** word, and nothing else, as long as the words after it are free. That is Lab 5.)

## Lab 2: write a filter

**Goal.** A program that reads its input and writes it changed: a **filter**, like `SORT` or `FIND` ([chapter 6](06-redirection-pipes-and-filters.md)). It should shout.

**Steps.** Type this into `UPPER.C` with `EDIT`, compile it, and use it three ways:

```c
/* UPPER.C -- a filter: copy the input to the output in capitals */
#include "dosmod.h"
#include <stdio.h>
#include <ctype.h>

void main(void)
{
    int c;

    while ((c = getchar()) != EOF)
        putchar(toupper(c));
}
```

```text
MEM2:\>cc upper.c
449 words, 46 code and 26 data relocations -> _CCTMP.COM
UPPER.COM written
MEM2:\>type hello.bas | upper
MEM2:\>upper < hello.bas > shout.txt
MEM2:\>type shout.txt
```

**Answer.** Both ways give the file in capitals:

```text
REM THE FIRST PROGRAM
PRINT "HELLO, WORLD!"
PRINT "2 + 3 ="; 2 + 3
```

The program has no idea where its input comes from or where its output goes. `getchar` reads what the shell gives it, the keyboard or a file or the end of a pipe, and `putchar` writes through `os->putc`, which the shell has pointed at the screen or a file. That is the whole idea of a filter, and the reason `sort`, `find` and your `UPPER` can be chained.

(`getchar` follows `<` and `|` since the change of this release; before it, a `CC` program's `getchar` always waited for a key.)

**Going on.**

- Make `LOWER`, and `SWAP`, which exchanges the case of every letter.
- Number the lines (`1: ...`): you need a counter, and `printf("%d: ", n)` at the start of each line.
- `UPPER` run with no redirection reads the keyboard. How does it end? (Read `fgetc` in `C:\INC\STDIO.H`; the test is there.)

## Lab 3: add a command without touching the system

**Goal.** Add a command to a running V32DOS using only files on the card: an **alias**, which needs no program at all, then one that replaces a system command.

**Steps.** Every command is a file, and a built-in command's file is a one-line stub ([chapter 24](24-how-v32dos-works.md#stop-4-the-shell)). Make a new name for `DEL`:

```text
MEM2:\>echo V32COM BUILTIN DEL> zap.com
MEM2:\>type zap.com
V32COM BUILTIN DEL
MEM2:\>echo x> junk.txt
MEM2:\>zap junk.txt
MEM2:\>dir junk.txt
File not found
```

Then replace a command: copy your `UPPER.COM` to a directory on the `PATH` that comes **before** `C:\DOS`, under the name of a system command that you do not need (not `DIR`!), and run that name. (Remember `PATH` is searched in order and `C:\DOS` last of all, [chapter 10](10-autoexec-bat-and-the-path.md).)

**Answer.** `ZAP` works because the shell looks for `ZAP.COM`, reads its first line, sees `V32COM BUILTIN DEL`, and runs the built-in `DEL` with the rest of the line. The file **is** the command; nothing was added to the system. For the replacement, the file found first wins: the same search that finds `DEL` finds your program, so the name belongs to whichever file is earliest on the path.

**Going on.** Which commands can be aliased this way, and which cannot? (Only those with a built-in twin in the cartridge; a command that is a program, such as `FIND`, has no stub to name. A new name for a program is a batch file that runs it, [chapter 8](08-batch-files.md).)

## Lab 4: port a program

**Goal.** Take a small C program written for a PC and make it a V32DOS command, noting what had to change. The program is a `wc`:

```c
/* wc.c -- the PC original */
#include <stdio.h>
#include <ctype.h>

int main(int argc, char **argv)
{
    FILE *f;
    int c, in_word = 0, lines = 0, words = 0, chars = 0;

    if (argc < 2) { fprintf(stderr, "usage: wc file\n"); return 2; }
    f = fopen(argv[1], "r");
    if (f == NULL) { printf("wc: cannot open %s\n", argv[1]); return 1; }
    while ((c = fgetc(f)) != EOF) {
        chars++;
        if (c == '\n') lines++;
        if (isspace(c)) in_word = 0;
        else if (!in_word) { in_word = 1; words++; }
    }
    fclose(f);
    printf("%d %d %d %s\n", lines, words, chars, argv[1]);
    return 0;
}
```

**Steps.** Write the version for the console and run it. Look for four things: where the program's start is, where its arguments come from, how it reports a failure, and what it includes.

**Answer.** The port is `WC.C`:

```c
/* WC.C -- the port of a small PC program: WC name  (lines, words, characters) */
#include "dosmod.h"
#include <stdio.h>
#include <ctype.h>

void main(void)
{
    FILE *f;
    int c, in_word = 0, lines = 0, words = 0, chars = 0;

    f = fopen(os->args, "r");
    if (f == NULL) {
        printf("wc: cannot open %s\n", os->args);
        os->set_errorlevel(1);
        return;
    }
    while ((c = fgetc(f)) != EOF) {
        chars++;
        if (c == '\n')
            lines++;
        if (isspace(c))
            in_word = 0;
        else if (!in_word) {
            in_word = 1;
            words++;
        }
    }
    fclose(f);
    printf("%d %d %d %s\n", lines, words, chars, os->args);
}
```

```text
MEM2:\>cc wc.c
2339 words, 208 code and 36 data relocations -> _CCTMP.COM
WC.COM written
MEM2:\>wc hello.bas
3 15 67 hello.bas
MEM2:\>wc nosuch.bas
wc: cannot open nosuch.bas
```

The four changes:

| on a PC | on V32DOS | why |
|---|---|---|
| `int main(int argc, char **argv)` | `void main(void)` | a module's start is `main` with no arguments |
| `argv[1]` | `os->args` | the arguments are **one string**, not an array |
| `return 1;` | `os->set_errorlevel(1); return;` | a command's exit status is set through the table; `main` returns nothing |
| `#include <stdio.h>` | add `#include "dosmod.h"` first | `dosmod.h` gives the table `os`; `<stdio.h>` is the small library of [chapter 22](22-cc-compiling-c-on-the-console.md) on top of it |

Everything else, the `fopen`/`fgetc`/`printf`/`isspace`, is unchanged. That is what the small library is for. What you cannot port without more work: anything with `scanf`, `exit`, `%f` output, or an `argv` that holds several arguments.

**Going on.** Handle **several** file names: split `os->args` at the blanks yourself. (Does a name with a space in it exist on V32DOS?) Then print the count line-by-line when the name is `-l`.

## Lab 5: break a volume and repair it

**Goal.** Damage a card on purpose, see what `CHKDSK` says, and repair it by hand. This uses Lab 1's knowledge of the directory.

**Steps.**

1. Make a card with two files:

```text
python3 -c 'open("lab2.memc","wb").write(b"V32-MEMC"+bytes(1048576))'
v32mem format lab2.memc
printf 'first file\n' > a.txt
printf 'second one is longer\n' > b.txt
v32mem insert lab2.memc a.txt '\A.TXT'
v32mem insert lab2.memc b.txt '\B.TXT'
```

2. Read it with `readcard.py`. You should find `\A.TXT` at 12,504 (size 11) and `\B.TXT` at 12,515 (size 21).
3. **Break it.** Make `B.TXT` start where `A.TXT` starts: write 12,504 into the **start word** of entry 1. The word is at index 24 + 65 × 1 + 63 = 152 (the file has 8 header bytes first):

```python
import struct
f = open('lab2.memc', 'r+b')
f.seek(8 + 4 * (24 + 65 * 1 + 63))
f.write(struct.pack('<I', 12504))
f.close()
```

4. Use the card with V32DOS (as `MEM:`) and run, in order: `DIR`, `TYPE B.TXT`, `CHKDSK MEM:`, `CHKDSK MEM: /F`.
5. **Repair it** with the same script, writing 12,515 back, and run `CHKDSK MEM:` and `TYPE B.TXT` again.

**Answer.** `DIR` notices nothing:

```text
MEM:\>dir
A.TXT                      11 words
B.TXT                      21 words
```

but `TYPE B.TXT` shows the damage, because the second file is now read from the first one's data:

```text
MEM:\>type b.txt
first file
second one
```

and `CHKDSK` finds it:

```text
MEM:\>chkdsk mem:
Checking MEM:  (V32DOS DISK V1, word addressed)
  \A.TXT and \B.TXT overlap, units 12504..12514: copy both out

  2 file(s) and 0 directories in 2 of 192 entries
  32 word(s) in files, of 233,256 usable
  233,235 free in 1 gap(s), the largest 233,235: fragmentation 0%
  1 problem(s) found: CHKDSK /F fixes the ones it can
```

`CHKDSK /F` does **not** fix this one, and says so by printing the same finding again ("copy both out"). It cannot know which of the two files is the right one, and any guess would destroy data. The advice is right: copy what you can to another volume, then reformat. Here, because you know what the entry **was** (it held `\B.TXT` at 12,515), you can mend it by hand:

```text
MEM:\>chkdsk mem:
Checking MEM:  (V32DOS DISK V1, word addressed)

  2 file(s) and 0 directories in 2 of 192 entries
  32 word(s) in files, of 233,256 usable
  233,224 free in 1 gap(s), the largest 233,224: fragmentation 0%
  No problems found.
MEM:\>type b.txt
second one is longer
```

The lesson is in what each tool knew. `DIR` read entries, and the entries were well formed. `TYPE` followed the start word and showed whatever was there. Only `CHKDSK` compares the entries **with one another**. A file system's consistency lives in the *relations* between its records, which is why a checker exists at all.

**Going on.**

- Break it the other way: give `A.TXT` a size that runs into `B.TXT`'s words. Which message appears?
- Zero a directory entry's path with the same script. Is the file still there? What does `CHKDSK` say about the words?
- Make a path with a character a directory cannot hold.

## Where next

The labs used the console and the host tools. [Chapter 26](26-v32bios.md) is the BIOS those labs ran under, [27](27-building-and-changing-v32dos.md) rebuilds the system itself, and [28](28-testing-and-debugging-with-v32sim.md) is how to **test** a change to it, which is the last skill the maintainers' chapters need.

---

← [24. How V32DOS works](24-how-v32dos-works.md) · [Index](README.md) · [26. V32BIOS](26-v32bios.md) →
