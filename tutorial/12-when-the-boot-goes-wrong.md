# 12. When the boot goes wrong

**Readers:** everyone who edits `CONFIG.SYS` (which is why this chapter follows it). Newcomers: read [The one rule](#the-one-rule) and [Locked volume](#a-locked-volume), then keep going.

Sooner or later a change to `CONFIG.SYS` or `AUTOEXEC.BAT` will give you a screen you did not expect. This chapter shows the ones that can happen, each one made on purpose, and the way back.

## Contents

- [The one rule](#the-one-rule)
- [A locked volume](#a-locked-volume)
- [Repairing with SETUP /R](#repairing-with-setup-r)
- [A bad SHELL=](#a-bad-shell)
- [An unrecognized line](#an-unrecognized-line)
- [AUTOEXEC.BAT that goes wrong](#autoexecbat-that-goes-wrong)
- [A checklist](#a-checklist)
- [Try it](#try-it)

## The one rule

**The system always reaches a prompt.** `CONFIG.SYS` and `AUTOEXEC.BAT` are only read, never required: a missing, empty or broken file costs you the setting, not the system. A line that cannot be understood is reported and skipped, a driver that cannot load says so, and in the worst case the cartridge's own `C:\COMMAND.COM` and `C:\DOS` are always there. The cartridge cannot be damaged by anything you type.

So the first thing to do when something looks wrong is: **read the top of the start-up report**, and then fix the file from the prompt.

## A locked volume

The most common surprise. `CONFIG.SYS` lost its `DEVICE=BYTEADDR.SYS` line (an edit slipped, or a line was commented out). The card is fine and so are the files; the system just cannot read a byte-addressed volume without the driver:

```text
MEM:     memory card partition, 3,753 words free
MEM2:    byte-addressed card (needs BYTEADDR.SYS)
RAM:     RAM disk, 118,568 words free, lost at power off
...
MEM2: is byte-addressed: put DEVICE=BYTEADDR.SYS in
CONFIG.SYS, or type BYTEADDR ON, to use it.

PATH MEM2:\DOS;C:\DOS
...
MEM:\>
```

The banner names the cause and both cures. Also, you landed on `MEM:`, not `MEM2:`, because the `DEVICE=MEM2:` line was lost with the rest. Until the volume is unlocked it refuses everything:

```text
MEM2:\>dir mem2:
MEM2: is byte-addressed: BYTEADDR.SYS is not loaded
```

**Cure for this session:** type `BYTEADDR ON`:

```text
MEM:\>byteaddr on
BYTEADDR.SYS is loaded for MEM: RAM: DISK:
  MEM: word-addressed
  RAM: word-addressed
  MEM2: byte-addressed
```

and `MEM2:` works at once, your files untouched. This lasts until the next restart. A mistyped path to something inside it just says `File not found`, as ever.

**Cure for good:** put `DEVICE=BYTEADDR.SYS` back in `MEM:\CONFIG.SYS` ([chapter 9](09-config-sys.md)), or let `SETUP /R` do it.

## Repairing with SETUP /R

`SETUP /R` is **repair**: it reinstalls the commands that are missing and rewrites `CONFIG.SYS`, **without erasing anything**. With the volume that holds the commands named, from the unlocked prompt above:

```text
MEM:\>setup /r mem2:
  V32DOS SETUP                                                    ESC cancels

Install source: CART:

Installing V32DOS on MEM2:, booting from MEM:. Your files are not touched.

Drivers needed: BYTEADDR.SYS

Commands to copy to MEM2:\DOS: 35 files, 49,681 bytes.
Optional, each one on its own: 3 files, 73,985 bytes in all.
MEM2: has 886,848 bytes to use.

38 files were already there and are left alone.
Rewriting CONFIG.SYS (other lines kept)

MEM2: has 392,333 bytes free.
SETUP is complete. Restart the console to boot from MEM:
```

"Other lines kept" is the useful part: a comment of your own, a `RAMDISK=` line, a `PATH=` survive, and the missing `DEVICE=` lines are put back:

```text
MEM:\>type mem:\config.sys
REM V32DOS configuration, written by SETUP.
DEVICE=BYTEADDR.SYS
REM oops
DEVICE=MEM2:
```

(`REM oops` was a line added for the test, still there.)

> [!WARNING]
> **Name the volume.** Plain `SETUP /R`, with no name, repairs `MEM:`. If the commands live on `MEM2:`, as in the two-volume layout, that is the wrong place, and it will say so rather than do it:
>
> ```text
> MEM: has 3,753 words to use.
> There is no room on MEM: for the commands; use a larger volume.
> SETUP ended without changes.
> ```
>
> "Ended without changes" means exactly that, so nothing is hurt. Run it again as `SETUP /R MEM2:`.

## A bad SHELL=

A `SHELL=` line that names a file that is not there, or not a shell:

```text
SHELL=MEM2:\NOSUCH.COM
```

is reported, and the system falls back to the cartridge's:

```text
Keyboard: v32kbd device on gamepad port 2
Bad or missing Command Interpreter: MEM2:\NOSUCH.COM
Command interpreter: C:\COMMAND.COM

MEM2:\>
```

You get a normal prompt. Remove or correct the line; no repair is needed.

## An unrecognized line

```text
V32DOS Version 20261206-dev
A DOS for the Vircon32 fantasy console
Unrecognized command in CONFIG.SYS:
  FROBNICATE=yes
```

The line is skipped and everything else in the file is applied. Fix the spelling. (The report is at the very top; with a long `AUTOEXEC.BAT` it can scroll away, so look for it right after a restart.)

## AUTOEXEC.BAT that goes wrong

A batch file at boot behaves like any other: a bad line prints its error and the file **goes on** with the next one, and a command that is missing says `Bad command or file name`. If a line **never returns** (an `EDIT`, a `PAUSE`, a loop), the boot waits at it; that is the same as the file being correct, so press a key or leave the program. If you cannot, restart.

A line that **shadows** a system command can look like a failure: a `MYBIN\DIR.BAT` that does something other than directories will do that every time you type `dir`. Check `PATH` and look in the first directory on it, as in [chapter 10](10-autoexec-bat-and-the-path.md#shadowing-a-system-command).

To start without your `AUTOEXEC.BAT` at all, rename it from the prompt (`REN MEM:\AUTOEXEC.BAT AUTOEXEC.OLD`); the cartridge's has no way to be broken.

## A checklist

1. **Read the top** of the report. Is there a driver or an `Unrecognized` line?
2. **Locked volume?** `BYTEADDR ON` (or `SPACESAVE` for a compressed one), then work.
3. **Wrong shell?** Remove the `SHELL=` line.
4. **Missing commands?** `SETUP /R <volume>:`; your files stay.
5. **Nothing makes sense?** `TYPE MEM:\CONFIG.SYS` and `TYPE MEM:\AUTOEXEC.BAT` and read them as if somebody else had written them.
6. **Still stuck?** `COPY C:\CONFIG.SYS MEM:\CONFIG.SYS` restores a working model file (edit it for your layout, adding the `DEVICE=BYTEADDR.SYS` line if you use byte volumes).
7. **Last resort.** Run SETUP again: it erases the card, so only after your files are copied out.

## Try it

1. **Everyone.** Comment out `DEVICE=BYTEADDR.SYS` with `REM`, restart, find the banner, type `BYTEADDR ON`, and put the line back.
2. **System builders.** Add a nonsense `SHELL=` line, restart, read the message, remove it.
3. **System builders.** Run plain `SETUP /R` when the commands are on `MEM2:`, and then `SETUP /R MEM2:`. What differs in the text?
4. **Programmers.** Why is it safe for `SETUP /R` to rewrite `CONFIG.SYS` yet keep your other lines? What would break if it replaced the file?
5. **Advanced.** The boot volume is read before any driver loads. What does that rule out for the boot volume (compression? byte addressing?), and where in this chapter did that show?

That finishes Part III. Part IV, storage, starts with [chapter 13](13-partitions-volumes-and-care.md).

---

← [11. Setups for different uses](11-setups-for-different-uses.md) · [Index](README.md) · [13. Partitions, volumes and care](13-partitions-volumes-and-care.md) →
