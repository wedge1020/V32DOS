# 5. Working with many files

**Readers:** newcomers (all of it), system builders (the last two sections). Programmers and students: the notes on how wildcards are matched and on what `CHKDSK` reads are for you.

[Chapter 4](04-the-prompt-drives-and-files.md) handled files one at a time. This chapter is about **groups** of files: the wildcards `*` and `?`, copying and moving in bulk, and the two housekeeping tools, `CHKDSK` and `DEFRAG`. Everything is on the `MEM2:` volume of the layout from [chapter 3](03-first-boot-and-setup.md), and a line that starts with a prompt is what you type.

## Contents

- [A directory to play in](#a-directory-to-play-in)
- [Wildcards](#wildcards)
- [Copying many files](#copying-many-files)
- [Renaming many files](#renaming-many-files)
- [Moving](#moving)
- [Deleting many files](#deleting-many-files)
- [When a command fails](#when-a-command-fails)
- [Is the card healthy? CHKDSK](#is-the-card-healthy-chkdsk)
- [Tidying the free space: DEFRAG](#tidying-the-free-space-defrag)
- [Try it](#try-it)

## A directory to play in

Make a directory and put five small files in it. (`echo` with `>` was the trick of the last chapter.)

```text
MEM2:\>md work
MEM2:\>cd work
MEM2:\WORK>echo one > a.txt
MEM2:\WORK>echo two > b.txt
MEM2:\WORK>echo ten > ab.txt
MEM2:\WORK>echo print "hi" > prog1.bas
MEM2:\WORK>echo print "yo" > prog2.bas
MEM2:\WORK>dir

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\WORK

.                   <DIR>
..                  <DIR>
A.TXT                       4 bytes
AB.TXT                      4 bytes
B.TXT                       4 bytes
PROG1.BAS                  11 bytes
PROG2.BAS                  11 bytes

     5 file(s) 34 bytes
     2 dir(s)
     392,299 bytes free
```

`DIR` lists the directories first, then the files, each group in name order. Notice that `ab.txt` falls between `a.txt` and `b.txt`: names are sorted letter by letter, not by length.

## Wildcards

A **wildcard** stands for part of a name, so one command can name many files. There are two:

| wildcard | matches |
|---|---|
| `*` | any run of characters, including none |
| `?` | exactly one character |

They work in the **last part** of a name (the file name, not the directories before it), in `DIR`, `COPY`, `MOVE`, `REN` and `DEL`.

```text
MEM2:\WORK>dir *.txt

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\WORK

A.TXT                       4 bytes
AB.TXT                      4 bytes
B.TXT                       4 bytes

     3 file(s) 12 bytes
     0 dir(s)
     392,299 bytes free
```

`*.txt` is "anything ending in `.txt`". Note that the `.` and `..` entries are not shown: they do not match. `?` is for when you want to be more exact:

```text
MEM2:\WORK>dir a?.txt

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\WORK

AB.TXT                      4 bytes

     1 file(s) 4 bytes
     0 dir(s)
     392,299 bytes free
```

`a?.txt` wants `a`, then exactly one more character, then `.txt`: `ab.txt` qualifies, `a.txt` (nothing between) does not. And parts combine: `p*.bas` is "starts with p, ends in `.bas`":

```text
MEM2:\WORK>dir p*.bas
...
PROG1.BAS                  11 bytes
PROG2.BAS                  11 bytes

     2 file(s) 22 bytes
```

(The headers are the same as above and are left out from here on.)

> [!NOTE]
> **Programmers:** the **shell** expands nothing. A command is given the pattern as typed and does the matching itself, which is why a pattern works in the last part of a name only, and why `FOR` has its own expansion (chapter 8). If you write a command that takes patterns, [chapter 21](README.md#reading-order) shows the call that does the matching for you.

## Copying many files

`COPY` with a pattern needs a destination that is a **directory or a device**, and every file keeps its name. Each one is listed as it goes:

```text
MEM2:\WORK>copy *.bas ram:
PROG1.BAS
PROG2.BAS
2 file(s) copied
MEM2:\WORK>dir ram:

 Volume in RAM: is V32DOS RAM DISK
 Directory of RAM:\

.                   <DIR>
..                  <DIR>
PROG1.BAS                  11 bytes
PROG2.BAS                  11 bytes

     2 file(s) 22 bytes
     2 dir(s)
     510,346 bytes free
```

`COPY *.* dir` copies everything in a directory. This is the usual way to back a directory up:

```text
MEM2:\>md backup
MEM2:\>copy work\*.* backup
B.TXT
AB.TXT
PROG1.BAK
PROG2.BAK
4 file(s) copied
```

If a copy fails part-way, for instance because the disk fills, the half-written file is removed again and the run stops, so you never keep a partial file under a good name.

## Renaming many files

`REN` takes patterns on both sides. The new name is a pattern over each old one: `*` keeps the rest of the name or extension, and `?` keeps the character at its place.

```text
MEM2:\WORK>ren *.bas *.bak
PROG1.BAS -> PROG1.BAK
PROG2.BAS -> PROG2.BAK
2 file(s) renamed
```

Every match is renamed, in place, and shown. Another example: `REN *.TXT N?.DAT` turns `ZETA.TXT` into `NE.DAT`, because the `?` keeps the character at its position (the `E`) and the `N` is new.

## Moving

`MOVE` is `COPY` followed by `DEL`, done carefully. Within one drive it is only a rename of the directory entry, so it is instant and works on directories too. To another drive it copies the file and deletes the original **only once the copy is complete**.

```text
MEM2:\WORK>move a.txt ..
MEM2:\WORK>cd ..
MEM2:\>dir

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\

.                   <DIR>
..                  <DIR>
DOS                 <DIR>
WORK                <DIR>
A.TXT                       4 bytes

     1 file(s) 4 bytes
     4 dir(s)
```

The destination can be a directory (`..` is the parent here) or a new name. A directory cannot be moved to another drive.

## Deleting many files

```text
MEM2:\>del work\*.bak
2 file(s) deleted
MEM2:\>dir work

 Volume in MEM2: is V32DOS DISK V1
 Directory of MEM2:\WORK

.                   <DIR>
..                  <DIR>
AB.TXT                      4 bytes
B.TXT                       4 bytes

     2 file(s) 8 bytes
     2 dir(s)
     392,291 bytes free
```

> [!WARNING]
> There is no undelete, and `DEL *.*` removes everything in the directory without asking. Before a wildcard `DEL`, run the same pattern through `DIR` and read the list: `dir work\*.bak`, and only then `del work\*.bak`.

## When a command fails

Commands report failure in two ways: a message, and an **exit status** that batch files can test. After a failing `COPY`:

```text
MEM2:\>copy nosuch.txt x
File not found
MEM2:\>echo %ERRORLEVEL%
1
```

`%ERRORLEVEL%` is the status of the last command: 0 for success, 1 for an error such as "File not found". Chapter 8 uses it in `IF ERRORLEVEL`. (The status is cleared before every command except `ECHO`, `SET` and `PATH`, which is why `ECHO %ERRORLEVEL%` can show the one before.)

## Is the card healthy? CHKDSK

`CHKDSK` reads the volume's directory and reports on it:

```text
MEM2:\>chkdsk
Checking MEM2:  (V32DOS DISK V1, byte addressed)

  45 file(s) and 3 directories in 48 of 192 entries
  494,557 byte(s) in files, of 886,848 usable
  392,291 free in 2 gap(s), the largest 392,269: fragmentation 1%
  DEFRAG MEM2: gathers the files and joins the free space
  No problems found.
```

Read it line by line. A volume has **192 directory entries**, and 48 are in use; that is the hard limit on files and directories per volume, whatever the space. The files take 494,557 bytes of 886,848. The free space is in **two gaps**, the largest 392,269 bytes, and "fragmentation 1%" says how much of the free space lies outside that largest gap.

`CHKDSK /V` lists every file with its size and where it starts, which is how you see the layout:

```text
MEM2:\>chkdsk /v
...
  \DOS\DEFRAG.COM                                30,724  at 477711
  \WORK                                    <DIR>
  \A.TXT                                              4  at 508435
  \WORK\B.TXT                                         4  at 508439
...
```

`CHKDSK /F` fixes what it safely can (entries that are unusable, duplicate names, missing directories) without losing a file, and says plainly what it will not touch. It sets the exit status to 0 (clean or all fixed) or 1 (problems left).

> [!NOTE]
> **Students:** look at what `CHKDSK` reports and what it does not. There is no list of free blocks and no allocation table. A volume is the table of 192 entries and then the files, each stored as **one run** of units starting where its entry says. The free space is simply whatever no entry covers. So a file can never be "fragmented", but the *free space* can be: delete files from the middle and gaps appear, and a new file bigger than every gap will not fit even if the total free space is enough. `FREE` cannot tell you that; `CHKDSK` can.

## Tidying the free space: DEFRAG

`DEFRAG` gathers the files at the start of the volume so the free space becomes one run. Run on its own it opens a full-screen map of the volume (ENTER starts, `A` looks again, ESC leaves). In a script, or to just do it, add `/Q`:

```text
MEM2:\>defrag /q
MEM2: moved 4 file(s), 30 bytes; gaps 2 -> 1, scattered 1% -> 0%
```

It is safe against Ctrl-C and a power cut: each file is first **copied** into free space, read back and compared, and only then does its directory entry point to the new copy. Until that single write, the old copy is the file. `DEFRAG /A` only looks.

If `DEFRAG` says no gap is large enough for a file, the volume is too full to rearrange: free some space first. If `CHKDSK` reports a damaged entry, run `CHKDSK /F` before `DEFRAG`.

## Try it

1. **Newcomers.** Make a directory `PICS` and five files in it with names such as `HOLIDAY1.TXT`, `HOLIDAY2.TXT`, `WORK1.TXT`. Use one wildcard copy to put only the `HOLIDAY` files in another directory, then check with `DIR`.
2. **Newcomers.** Explain, before you try it, what `ren *.txt *.old` does to `A.TXT`. Then check.
3. **System builders.** `CHKDSK` says "48 of 192 entries". How many more files and directories could you make on this volume, whatever the free space? How would you find out how many a *word-addressed* volume allows?
4. **Students.** Make 40 tiny files, delete every other one, and run `CHKDSK`. How many gaps are there? Then `DEFRAG /Q`. What changed in `CHKDSK`'s report, and what did not?
5. **Advanced.** A `COPY *.* RAM:` of a big directory stops part-way with a full RAM disk. What state are the files in? (The text says; check it.)

Next: [redirection, pipes and filters](06-redirection-pipes-and-filters.md).

---

← [4. The prompt, drives and files](04-the-prompt-drives-and-files.md) · [Index](README.md) · [6. Redirection, pipes and filters](06-redirection-pipes-and-filters.md) →
