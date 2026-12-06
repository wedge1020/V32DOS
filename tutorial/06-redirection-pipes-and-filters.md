# 6. Redirection, pipes and filters

**Readers:** newcomers (all of it); system builders (the sections on `TEMP`). Advanced users: the note on how a pipe is really run.

Most commands print their answer on the screen. This chapter is about **moving** that answer somewhere else (into a file, into another command) and about three small commands, **filters**, that read text and print some of it back: `FIND`, `SORT` and `MORE`. Combined, they let you do in one line what would otherwise need a program.

## Contents

- [Where output goes](#where-output-goes)
- [Redirection: > and >>](#redirection--and-)
- [Input: <](#input-)
- [Throwing output away: NUL](#throwing-output-away-nul)
- [The filters](#the-filters)
- [Pipes](#pipes)
- [TEMP: keeping pipes off the card](#temp-keeping-pipes-off-the-card)
- [Quotes](#quotes)
- [FOR at the prompt](#for-at-the-prompt)
- [Try it](#try-it)

## Where output goes

Every command has an **output**, normally the screen, and many have an **input**, normally the keyboard. The shell lets you change both for one command, with four marks:

| mark | meaning |
|---|---|
| `cmd > file` | the output goes into the file (made empty first) |
| `cmd >> file` | the output is added to the end of the file |
| `cmd < file` | the input comes from the file |
| `cmd1 \| cmd2` | the output of `cmd1` is the input of `cmd2` |

Everything a command prints follows the redirection, even its error messages.

## Redirection: > and >>

You have used `>` already. A file to work with:

```text
MEM2:\>echo apple > fruit.txt
MEM2:\>echo banana >> fruit.txt
MEM2:\>echo cherry >> fruit.txt
MEM2:\>echo apricot >> fruit.txt
MEM2:\>type fruit.txt
apple
banana
cherry
apricot
```

The first line uses `>`, which makes the file empty and writes `apple`. The next three use `>>`, which adds a line at the end. Using `>` by mistake in place of `>>` is the classic way to lose a file: it replaces what was there.

## Input: <

`<` feeds a file to a command that reads its input. Commands that read from the keyboard when nothing is redirected (the filters, below) read the file instead:

```text
MEM2:\>sort < fruit.txt > sorted.txt
MEM2:\>type sorted.txt
apple
apricot
banana
cherry
```

That one line reads `fruit.txt`, sorts it and writes `sorted.txt`: both marks at once.

## Throwing output away: NUL

`NUL` is a file that discards what is written to it:

```text
MEM2:\>echo hidden > nul
```

Nothing appears and nothing is stored. It is for a command you run for its effect and whose chatter you do not want, such as `copy *.bas ram: > nul` in a batch file.

## The filters

A **filter** reads lines of text, from files or from its input, and prints some or all of them.

### FIND

`FIND "text" file` prints the lines that contain the text:

```text
MEM2:\>find "ap" fruit.txt
apple
apricot
```

Switches change what it does:

| switch | does | example result |
|---|---|---|
| `/C` | only counts the lines | `find /c "ap" fruit.txt` prints `2` |
| `/V` | the lines that do **not** contain it | `banana`, `cherry` |
| `/I` | ignores upper and lower case | `find /i "AP"` finds `apple` |
| `/N` | numbers the lines | `[1]apple` and `[4]apricot` |

```text
MEM2:\>find /n /i "AP" fruit.txt
[1]apple
[4]apricot
```

Several files are searched in one go, each result under a line of dashes with its name. Without a file, `FIND` reads its input, which is what makes it useful in a pipe.

### SORT

`SORT` prints the lines in order (up to 400 of them), and `/R` reverses:

```text
MEM2:\>sort fruit.txt
apple
apricot
banana
cherry
MEM2:\>sort /r fruit.txt
cherry
banana
apricot
apple
```

### MORE

`MORE` shows text a **screenful at a time** when the output goes to the screen, and waits for a key; ESC stops. With a short file there is nothing to wait for:

```text
MEM2:\>more fruit.txt
apple
banana
cherry
apricot
```

It earns its place with long output: `help | more`, `type README.TXT | more`.

## Pipes

A **pipe**, written `|`, connects the output of one command to the input of the next:

```text
MEM2:\>type fruit.txt | sort
apple
apricot
banana
cherry
```

`TYPE` prints the file, and `SORT` sorts what it receives. Pipes chain, up to four to a line:

```text
MEM2:\>type fruit.txt | find "an" | sort
banana
```

Read it left to right: print the file; keep the lines with `an`; sort them. You can build up a pipeline one stage at a time and run it after each, which is how people write them.

Any command's output can be a pipe's input. This one filters a directory listing:

```text
MEM2:\>dir /w | find "TXT"
[.]             [..]            [DOS]           FRUIT.TXT       SORTED.TXT
```

(The `DIR /W` listing puts several names on one line, so one line matches and the whole line is printed. Without `/W` each file has its own line, and only the matching files appear.)

> [!NOTE]
> **Advanced:** V32DOS pipes are not concurrent. `cmd1` runs to completion with its output written to a temporary file, `PIPE0.TMP`; then `cmd2` runs with that file as its input, and the file is deleted. The two never run at the same time. That is why pipes work on a machine with no multitasking, and why a pipe's temporary file lives on a disk, which the next section is about.

## TEMP: keeping pipes off the card

The temporary file goes to the directory named by the variable `TEMP`, or to the current directory if `TEMP` is not set. Two things follow:

- on the **memory card**, every pipe writes and deletes a file, a little wear on a card you want to last, and a failure if the volume is full or read-only (such as `C:`);
- on the **RAM disk** it costs nothing.

So point `TEMP` at the RAM disk:

```text
MEM2:\>set temp=r:\
MEM2:\>type fruit.txt | sort
apple
apricot
banana
cherry
```

The result is the same; the card is left alone. To make it permanent, put `SET TEMP=R:\` in `AUTOEXEC.BAT` ([chapter 10](README.md#reading-order)).

## Quotes

Words in quotation marks are left alone by the shell, so a mark inside them is just text:

```text
MEM2:\>echo "a>b"
"a>b"
```

Note that the quotes are printed too: `ECHO` prints exactly what it is given.

## FOR at the prompt

The `FOR` command repeats a command over a list, and it works at the prompt as well as in batch files (chapter 8). At the prompt the variable has one `%`:

```text
MEM2:\>for %f in (fruit.txt sorted.txt) do find /c "a" %f
3
3
```

Each file in the list is taken in turn as `%f` and counted: three lines in each contain an `a`. A name with `*` or `?` in the list stands for the files that match.

## Try it

1. **Newcomers.** Build a three-line file of your friends' names with `>` and `>>`. Show it sorted, then sorted backwards.
2. **Newcomers.** What is the difference between `echo hi > a.txt` run twice and `echo hi >> a.txt` run twice? Predict, then check with `type`.
3. **Programmers.** Write one line that counts how many `.BAS` files are in a directory. (Hint: `DIR` prints a line for each, and `FIND /C` counts lines.)
4. **System builders.** Set `TEMP` to the RAM disk and run a three-stage pipe. Use `DIR R:` before and after: is anything left behind?
5. **Advanced.** A pipe's first stage runs completely before the second begins. Name one thing that works on a real concurrent system and cannot here. (Hint: a first stage that never ends.)

Next: [writing text with EDIT](07-writing-text-with-edit.md).

---

← [5. Working with many files](05-working-with-many-files.md) · [Index](README.md) · [7. Writing text with EDIT](07-writing-text-with-edit.md) →
