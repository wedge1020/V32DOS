# 23. ZM: Zork and the Z-machine

**Readers:** everyone who wants a game, and programmers who want to see a module with a runtime of its own. `ZM.COM` plays Infocom-style text adventures, on the console, from a **story file** that you provide.

## Contents

- [What ZM is](#what-zm-is)
- [The story is not included](#the-story-is-not-included)
- [Getting Zork I](#getting-zork-i)
- [Playing](#playing)
- [Saving and restoring](#saving-and-restoring)
- [The screen](#the-screen)
- [What ZM does not do](#what-zm-does-not-do)
- [Try it](#try-it)

## What ZM is

The **Z-machine** is a small virtual computer that Infocom invented for its text adventures. A game is not a program for a real computer: it is a *story file*, bytes for the Z-machine, and any computer with a Z-machine interpreter can play it. `ZM.COM` is such an interpreter, for **version 3** story files (`.Z3`): Zork, and the other games Infocom made for that version, or anything ZILF or Inform builds for it.

So there is nothing of any game in V32DOS. `ZM` is a command like `SORT`; the story is **data**, like a text file you give `SORT`.

```text
MEM2:\>zm zork1.z3
```

## The story is not included

V32DOS does not ship a story file; they are not ours to hand out. What the project does is make it easy to fetch one onto your own computer and use it there. For Zork I the source was released under the MIT licence in 2025, and the compiled story file is in its public repository, `github.com/historicalsource/zork1` (`COMPILED/zork1.z3`).

## Getting Zork I

On the computer where you build V32DOS, the script `tools/getzork.sh` fetches it, checks that it is a version 3 story file whose length matches its header, prints its SHA-256 (and compares it, if you tell it the one you expect), and keeps it as `games/ZORK1.Z3`:

```text
sh tools/getzork.sh
```

Then there are three places to put it:

| command | puts it | play it with |
|---|---|---|
| `sh tools/getzork.sh --cart` | in the cartridge (then `make games` and `make`); about 109,000 words of ROM | `ZM C:\GAMES\ZORK1.Z3` |
| `sh tools/getzork.sh --bios` | in V32BIOS's ROM disk (then rebuild the BIOS) | `ZM B:\GAMES\ZORK1.Z3` |
| `v32mem insert card.memc games/ZORK1.Z3 '\ZORK1.Z3'` | on a memory card, as any file | `ZM ZORK1.Z3` |

`sh tools/getzork.sh --file PATH` uses a copy you already have, and `--remove` takes it out of both again.

> [!IMPORTANT]
> A cartridge or BIOS built with a story inside is **for your own use**: do not pass it on.

> [!NOTE]
> **`v32mem insert` and carriage returns.** A text file loses its carriage returns on the way in, because cards carry LF only. A story file is not text, and an older `v32mem` stripped the 0x0D bytes inside it too (the copy was 570 bytes short, and `ZM` stopped with `[ZM: ... at N]`). Now a file that holds a NUL byte is taken as binary and inserted as it is. `-b` still forces raw bytes, and `-t` forces text.

The story is 86,838 bytes. `ZM` reads it a byte to a word, so the story takes about 87,000 words of the console's memory while you play, plus the interpreter's own working space.

## Playing

```text
MEM2:\>zm zork1.z3
```

`ZM` clears the screen and the story begins. Everything after that is the game: you type a command, press Enter, and read the answer.

![Zork I under ZM: the status line at the top, the first moves below](img/zork-play.png)

Three things the picture shows, and that are `ZM`'s:

- **The status line**, the reverse-video row at the top: the room, the score and the number of moves (some games show a time instead).
- **The text** below it, wrapped at 79 columns.
- **The prompt**, `>`, where you type.

The keyboard works as at the DOS prompt: Backspace edits the line, Enter ends it. **The first moves of the game** are the ones in the picture: `open mailbox` and `take leaflet`. From there you are on your own: that is the game.

When the text fills the screen, `ZM` stops with **`[MORE]`** after 21 lines, so that you can read before it scrolls; press a key and it goes on.

`QUIT` in the game ends it, and so does the story coming to its end. `ZM` then prints `[ZM: the story has ended]` and you are back at the DOS prompt.

## Saving and restoring

Say `SAVE` in the game and `ZM` asks for a file name, with a default that is the story's name and `.SAV`:

```text
>save
Save to file [zork1.SAV]:
Ok.
```

Pressing Enter takes the default; a name of your own is typed in. The file goes in the **current directory**, so if that is read-only (the cartridge), start the game from a drive that is not, or type a drive prefix in the name (`MEM2:\ZORK1.SAV`). A save is a few hundred bytes: the part of the story's memory that changed, and where the game was.

`RESTORE` asks the same way:

```text
>drop leaflet
Dropped.

>restore
Restore from file [zork1.SAV]:
Ok.
```

and the game is as it was when you saved: the leaflet is in your hand again. `RESTART` begins again from the start. A save belongs to **its story**: `ZM` refuses one made by a different story file, and one that is damaged or not a `ZM` save at all.

## The screen

`ZM` is a worked example of what chapter 21 called a module with a runtime of its own. It loads a data file through the file API, owns the keyboard and the screen through the terminal calls, saves and restores as files, and frees everything when the game ends. Its source is `mod/zm.c`, over a thousand lines, and reads well beside `docs/MODULES.md`.

## What ZM does not do

- **Only version 3.** A version 4 or 5 story is refused: `ZM plays version 3 stories only (this one is version N).` (Zork I, Zork II and III, Planetfall and many others are version 3; later Infocom games are not.)
- **No sound, windows or timed input**: they are not part of version 3.
- A file shorter than a header (64 bytes) is refused with `That is not a story file.`
- If the story file is damaged, the interpreter stops with a message that names the byte address it reached, `[ZM: <reason> at N]`, and returns to the prompt: the system is not hurt.

## Try it

1. **Everyone.** Get Zork I with `tools/getzork.sh`, put it on your card with `v32mem insert`, and play for ten minutes. Draw a map as you go.
2. **Everyone.** `SAVE` before you do something risky. `RESTORE` after it goes wrong.
3. **Programmers.** Write a version 3 story with ZILF or Inform, and put it on the card. Does `ZM` play it?
4. **Students.** The story is data. A story file is bytes for a machine that does not exist. In what sense is `ZM` an *emulator*? What does it share with `v32sim`?
5. **Students.** Why does `ZM` read the story into memory a byte to a word? What would a byte-addressed volume change (nothing, as with `CAT` in chapter 20; say why)?
6. **Maintainers.** Insert the story with `-t` (text mode) and see what `ZM` says. How many bytes are missing, and which byte value was removed?
7. **Advanced.** Read `mod/zm.c`'s `step()`: how are opcodes decoded? Find the `quit` opcode (10) and the save opcode.

Next: [how V32DOS works](24-how-v32dos-works.md).

---

← [22. CC: compiling C on the console](22-cc-compiling-c-on-the-console.md) · [Index](README.md) · [24. How V32DOS works](24-how-v32dos-works.md) →
