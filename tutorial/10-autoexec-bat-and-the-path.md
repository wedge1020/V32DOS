# 10. AUTOEXEC.BAT and the PATH

**Readers:** system builders (all of it); newcomers who want a greeting and their own commands ([Making your own commands](#making-your-own-commands) is for you).

[Chapter 9](09-config-sys.md) configured the system *before* it starts. `AUTOEXEC.BAT` is the file that runs **after** it has started: an ordinary [batch file](08-batch-files.md) that the system runs for you at every boot, as if you had typed its lines at the prompt. It is where you set up the session.

## Contents

- [What runs, and when](#what-runs-and-when)
- [The one SETUP wrote](#the-one-setup-wrote)
- [The one on the cartridge](#the-one-on-the-cartridge)
- [Writing your own](#writing-your-own)
- [The PATH](#the-path)
- [Making your own commands](#making-your-own-commands)
- [Shadowing a system command](#shadowing-a-system-command)
- [Variables worth setting: TEMP](#variables-worth-setting-temp)
- [PATH in CONFIG.SYS or in AUTOEXEC.BAT?](#path-in-configsys-or-in-autoexecbat)
- [Try it](#try-it)

## What runs, and when

The order of a boot is:

1. `CONFIG.SYS`: drivers, RAM disks, the default drive.
2. The start-up report (drives, keyboard, which shell).
3. The shell, `COMMAND.COM`, is found and checked.
4. **`AUTOEXEC.BAT`**, from the root of the boot device.
5. The prompt.

`CONFIG.SYS` does not name it: if a file called `AUTOEXEC.BAT` is in the root of the boot device, it runs, and if there is none, nothing happens and you get the prompt straight away. Its lines are **echoed** as they run, so the start-up screen shows them (put `@echo off` first to hide them). Like `CONFIG.SYS`, it is read from the **boot device**, `MEM:` in the two-volume layout, not from `MEM2:`.

## The one SETUP wrote

```text
MEM2:\>type mem:\autoexec.bat
PATH MEM2:\DOS;C:\DOS
ECHO Welcome to V32DOS.
ECHO Type HELP for the commands, MEM or FDISK to look around.
DATE
TIME
```

Five lines. The first sets the search path so the commands on `MEM2:` come before the cartridge's. The two `ECHO`s are the greeting; `DATE` and `TIME` show the clock. Here is what they look like on screen, at the end of the start-up report, with each command echoed above its output:

```text
PATH MEM2:\DOS;C:\DOS
ECHO Welcome to V32DOS.
Welcome to V32DOS.
ECHO Type HELP for the commands, MEM or FDISK to look around.
Type HELP for the commands, MEM or FDISK to look around.
DATE
Current date is 01-01-2026
TIME
Current time is 00:00:04
MEM2:\>
```

The Vircon32 has no clock that survives power off, so `DATE` and `TIME` always start from the same moment: 1 January 2026, a few seconds past midnight. They are a good reminder of what a *batch file at boot* does and nothing more.

## The one on the cartridge

When there is no prepared card, the cartridge's own `AUTOEXEC.BAT` runs:

```text
CART:\>type c:\autoexec.bat
ECHO V32DOS booted from CART: (no formatted memory card).
SETUP /P
ECHO See C:\README.TXT for the full story.
DATE
TIME
```

`SETUP /P` is what offers the installer ("Run SETUP now?") on a blank card: `/P` means *ask first*, and it does nothing if the card is already prepared. That is how a fresh card gets its first screen. A `MEM:\AUTOEXEC.BAT` of your own replaces this file entirely; the cartridge's is only used when `MEM:` is not a V32DOS volume.

## Writing your own

Edit `MEM:\AUTOEXEC.BAT` (`EDIT MEM:\AUTOEXEC.BAT`) or build one with `ECHO` and `>`. This is the one used for the examples of this chapter:

```text
path mem2:\mybin;mem2:\dos;c:\dos
set temp=r:\
echo Welcome back.
date
```

After a restart:

```text
path mem2:\mybin;mem2:\dos;c:\dos
set temp=r:\
echo Welcome back.
Welcome back.
date
Current date is 01-01-2026
MEM2:\>
```

and the variables are in place:

```text
MEM2:\>set
TEMP=r:\
MEM2:\>path
PATH=MEM2:\MYBIN;MEM2:\DOS;C:\DOS
```

(`PATH` shows its directories in capitals; case does not matter in names.)

Things that belong in an `AUTOEXEC.BAT`:

- the `PATH` and `SET` lines for how you work;
- `DATE` and `TIME`, which you can leave out or keep;
- a greeting, a reminder, a list of your projects (`TYPE MEM2:\NOTES.TXT`);
- a call to another batch file of yours (`CALL MEM2:\MYBIN\START.BAT`) that does the rest, so that `AUTOEXEC.BAT` itself stays short enough to read;
- `@echo off` as the first line if you want a quiet start.

Things that do **not** belong in it: drivers and RAM disks (those are `CONFIG.SYS`, and are needed before this file can even run).

## The PATH

Type a word at the prompt and the system finds the command by looking, in order, in:

1. the **current directory** (`NAME.COM`, then `NAME.BAT`);
2. each directory of the **PATH**, in the order given, again `.COM` before `.BAT` in each;
3. and last of all `C:\DOS`, always, so that even an empty path cannot lose every command.

```text
MEM2:\>path
PATH=MEM2:\DOS;C:\DOS
```

The first directory that holds the name **wins**. That one rule is the whole mechanism behind this chapter's two interesting tricks.

A name with a **drive or a path** in it (`MEM2:\TOOLS\ZAP`) is looked for only there. A name with an **extension** (`HI.BAT`) is looked for only as written.

`PATH` with a list sets it, `PATH` alone shows it, and `PATH ;` empties it (leaving only the last-resort `C:\DOS`).

## Making your own commands

A command is a **file** on the path. So to make a command, put a file on the path:

```text
MEM2:\>copy c:\dos\dir.com mem2:\dos\ls.com
```

copies the system's `DIR` as `LS`: now `ls` does what `dir` does, because the file is a stub that says "run the built-in `DIR`". And a batch file is a command too:

```text
MEM2:\>edit mem2:\dos\ll.bat
```

with the one line `dir /w %1` makes `ll` a short listing from anywhere (try `ll \dos`). Both work from every directory, because `MEM2:\DOS` is on the path.

To keep your own commands apart from the system's, give them a directory of their own, such as `MEM2:\MYBIN`, and put it **first** on the path, as above.

## Shadowing a system command

Because the first match wins, a file of yours with the **same name** as a system command takes its place. Make a directory `MYBIN` ahead of the others on the path, and in it a batch file `VER.BAT`:

```text
@echo off
echo This is my VER, not the system's.
```

```text
MEM2:\>ver
This is my VER, not the system's.
```

Yours ran, not `C:\DOS\VER.COM`. Delete it and the system's comes back, nothing having been changed in between:

```text
MEM2:\>del mybin\ver.bat
MEM2:\>ver

V32DOS Version 20261206-dev
Vircon32 Disk Operating System
Keyboard through v32io (v32kbd)
Devices: MEM: (MEM2:-MEM8:) memory card, R: RAM disk, C: cartridge,
D: (DISK:-DISK8:) host disks (V32DEV.SYS),
B: BIOS ROM disk (needs V32BIOS: not present)
```

That is both the power and the danger of the search path. It lets you **wrap** a command, say a `DEL.BAT` that asks first, without touching the real one; and it lets a file with an innocent name quietly replace a command you trust. If a command does something you do not expect, look at `PATH`, and look in the first directory on it. (The cartridge's commands cannot be deleted; `PATH` can leave them out of the search, apart from that last-resort `C:\DOS`.)

> [!NOTE]
> **Students:** this is a small, complete example of what other systems call a *search path* or *PATH resolution* and of why it is also a classic security concern. Which directory should come first? Which should never be writable by someone else?

## Variables worth setting: TEMP

`SET TEMP=R:\` sends the temporary files of **pipes** to the RAM disk instead of the card ([chapter 6](06-redirection-pipes-and-filters.md#temp-keeping-pipes-off-the-card)). It is a good first line for any `AUTOEXEC.BAT` on a real card, because every pipe is otherwise a write and a delete on it.

Other variables you set are yours: `SET GAMES=MEM3:\GAMES` and then `CD %GAMES%` in any script.

## PATH in CONFIG.SYS or in AUTOEXEC.BAT?

You can set it in either: `PATH=` in `CONFIG.SYS`, or a `PATH` line in `AUTOEXEC.BAT`. They do the same thing. The practical differences:

| | `PATH=` in CONFIG.SYS | `PATH` in AUTOEXEC.BAT |
|---|---|---|
| set | before the shell is found, before `AUTOEXEC.BAT` | when that line runs |
| shows on screen | no | yes (echoed) |
| affects the start-up commands | all of them | the lines after it |
| convenient to change | one more line to find in a file that is about drivers | beside the other settings of your session |

A good rule: put it in `AUTOEXEC.BAT`, where the rest of your session's settings are, unless a *driver* or a start-up step needs it earlier.

## Try it

1. **Newcomers.** Add a greeting of your own to `MEM:\AUTOEXEC.BAT`, restart, and see it.
2. **System builders.** Make `MEM2:\MYBIN`, put it first on the path in `AUTOEXEC.BAT`, and write an `LL.BAT` there. Does `ll` work from `RAM:`?
3. **System builders.** Add `SET TEMP=R:\` and check with `SET` that it is there after a restart.
4. **Programmers.** Make a `MEM2:\MYBIN\DIR.BAT` that prints a line and then does `C:\DOS\DIR.COM %1`. What does `dir` now do? (Hint: a name with a path is looked for only there, so it does not find itself again.)
5. **Advanced.** The system's `COPY.COM` and the file `MEM2:\DOS\COPY.COM` are the same stub. If you put a different `COPY.COM` in `MYBIN`, is the one in `MEM2:\DOS` ever used again? When?

Next: [setups for different uses](11-setups-for-different-uses.md).

---

← [9. CONFIG.SYS](09-config-sys.md) · [Index](README.md) · [11. Setups for different uses](11-setups-for-different-uses.md) →
