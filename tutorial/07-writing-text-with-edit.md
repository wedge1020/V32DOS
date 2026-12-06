# 7. Writing text with EDIT

**Readers:** newcomers (all of it), and everyone who will write a batch file, a BASIC program or an assembly source: `EDIT` is how you write all of them on V32DOS.

`EDIT` is the full-screen text editor. It is deliberately small: you can learn it in five minutes, and it is the same on the console as in the examples of every later chapter.

## Contents

- [Starting EDIT](#starting-edit)
- [Typing and moving](#typing-and-moving)
- [The status line](#the-status-line)
- [Saving and leaving](#saving-and-leaving)
- [Editing an existing file](#editing-an-existing-file)
- [The limits](#the-limits)
- [A first batch file](#a-first-batch-file)
- [Editing the files that run at boot](#editing-the-files-that-run-at-boot)
- [Try it](#try-it)

## Starting EDIT

Type `EDIT` and a file name. If the file does not exist, it is created when you save:

```text
MEM2:\>edit notes.txt
```

The screen clears. The whole screen is the text, except the **bottom row**, which is the status line:

```text
(a blank screen: 23 rows of text)
...
F1=Save  ESC=Menu  notes.txt  Ln 1 Col 1 0/16384 words
```

The cursor is at the top left, in an empty file.

## Typing and moving

Everything you type goes into the text at the cursor. Here is a short shopping list typed in:

```text
Shopping list

bread
milk
eggs
...
F1=Save  ESC=Menu  notes.txt  Ln 5 Col 5 30/16384 words *
```

| key | does |
|---|---|
| any letter, digit, symbol | types it |
| **ENTER** | starts a new line |
| **Backspace** | deletes the character before the cursor |
| **Delete** | deletes the character at the cursor |
| **Tab** | types four spaces |
| **arrow keys** | move the cursor |
| **F1** | saves the file |
| **ESC** | opens the menu |

The cursor is where typing appears. There is no mouse, no selection, no cut and paste; for moving a block of text you retype it, or move whole files with `COPY` and a pipe (chapter 6).

> [!NOTE]
> **Gamepad users:** without a keyboard, the gamepad has an on-screen keyboard: B is Esc, X is Backspace, Y is Space, START is Enter, and A types the highlighted key. It is slow, and a real keyboard is worth the trouble ([chapter 2](02-getting-it-running.md#the-keyboard)).

## The status line

```text
F1=Save  ESC=Menu  notes.txt  Ln 5 Col 5 30/16384 words *
```

| part | meaning |
|---|---|
| `F1=Save  ESC=Menu` | the two keys you need |
| `notes.txt` | the file being edited |
| `Ln 5 Col 5` | the cursor's line and column |
| `30/16384 words` | the size of the text, out of the most the editor can hold |
| `*` | the text has changed since it was last saved |

The `*` is the one to watch. When it is there, what is on the screen is not what is in the file.

## Saving and leaving

Press **F1** to save. The `*` goes away:

```text
F1=Save  ESC=Menu  notes.txt  Ln 5 Col 5 30/16384 words
```

Save often; there is no automatic save and no undo. To leave, press **ESC**. The status line turns into a menu:

```text
S=Save and exit  Q=Exit without saving  ESC=Keep editing
```

`S` saves and returns to the prompt; `Q` leaves without saving (if the text has changed, `EDIT` asks once more before throwing the change away); ESC goes back to editing. After `S`:

```text
MEM2:\>type notes.txt
Shopping list

bread
milk
eggs
```

The file is exactly what you typed.

## Editing an existing file

Give `EDIT` the name of a file that exists and it opens with its text on the screen, the cursor at the start. Use the arrows to reach the place you want, type, and save. This is how you change any text file on the card:

```text
MEM2:\>edit notes.txt
MEM2:\>edit mem2:\dos\ll.bat
MEM2:\>edit r:\scratch.txt
```

A path works as in any command: the drive and directories are as you give them, and **directories that do not exist are created** when you save.

> [!WARNING]
> The cartridge's disk `C:` is read-only, so a file from there cannot be saved back. To change something that lives on `C:`, copy it to the card first and edit the copy (the last section does this with the boot files).

## The limits

- **16,384 characters** per file: about six pages of text. The status line shows how much is left. A file larger than the limit cannot be opened whole.
- The file is kept **entirely in memory** while it is open and written when you save.
- One file at a time.

For a bigger text, split it into several files. You can join them again with `TYPE` and redirection (chapter 6): `type part1.txt > book.txt`, then `type part2.txt >> book.txt`.

## A first batch file

A **batch file** is a text file of commands, run by its name. Write one:

```text
MEM2:\>edit hello.bat
```

Type these three lines:

```text
@echo off
echo Hello from a batch file.
dir /w
```

Press **ESC**, then **S** to save and exit. Now run it by name, without the extension:

```text
MEM2:\>hello
```

The shell looked for `HELLO.COM` and then `HELLO.BAT`, found the second, and ran its lines as if you had typed them. (`@echo off` stops the shell from printing each line before running it. [Chapter 8](08-batch-files.md) is all about batch files.)

> [!NOTE]
> **Everyone, once:** the extension decides what a file *is*. `.BAT` is a batch file, `.COM` a program, `.SYS` a driver, `.BAS` a BASIC program, `.TXT` is just text. The system looks at the extension when you type a name to run.

## Editing the files that run at boot

The two files the system reads at every start are plain text, and `EDIT` changes them:

```text
MEM2:\>edit mem:\config.sys
MEM2:\>edit mem:\autoexec.bat
```

Remember that on the layout of [chapter 3](03-first-boot-and-setup.md) they are on `MEM:`, the small boot volume, not on `MEM2:` where you work. Changes take effect at the next restart. [Chapters 9 and 10](README.md#reading-order) are about what to put in them. Edit with care: a typo in `CONFIG.SYS` can stop the machine booting from the card, and chapter 12 shows how to recover.

> [!TIP]
> Before editing a boot file, copy it: `copy mem:\config.sys mem:\config.old`. If the edit goes wrong, you copy it back from the cartridge's own prompt.

## Try it

1. **Newcomers.** Write a five-line note with `EDIT`, save it with F1 and leave with ESC then `S`. Check it with `TYPE`.
2. **Newcomers.** Open it again, change a word, and leave with ESC then `Q`. What does `EDIT` do, and what does the file contain afterwards?
3. **Programmers.** `EDIT` a file at a path that does not exist (`edit mem2:\projects\demo\a.txt`). Did it work? What does `DIR mem2:\projects` show?
4. **System builders.** Make a copy of `MEM:\AUTOEXEC.BAT`, add `ECHO Welcome back` to the copy, and compare with `TYPE`. Do not replace the original until chapter 10.
5. **Advanced.** The status line counts "words", and one character is one word. Does saving the same text to a *byte-addressed* volume change the editor's limit? (Careful: the limit is the editor's buffer, not the volume's.)

Next: [batch files](08-batch-files.md).

---

← [6. Redirection, pipes and filters](06-redirection-pipes-and-filters.md) · [Index](README.md) · [8. Batch files](08-batch-files.md) →
