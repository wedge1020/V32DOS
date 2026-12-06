# 24. How V32DOS works

**Readers:** students, and anyone who wants to know what happens between pressing a key and seeing a result. This is a guided tour of the system's parts, in the order a computer meets them. Each stop names the source file, so you can read the real thing; the next chapter ([25](25-labs.md)) has exercises that use it.

Nothing here needs to be memorised. The point is a map.

## Contents

- [The whole thing on one page](#the-whole-thing-on-one-page)
- [Stop 1: power on](#stop-1-power-on)
- [Stop 2: `main` and the boot](#stop-2-main-and-the-boot)
- [Stop 3: devices and the file system](#stop-3-devices-and-the-file-system)
- [Stop 4: the shell](#stop-4-the-shell)
- [Stop 5: the program loader](#stop-5-the-program-loader)
- [Stop 6: drivers](#stop-6-drivers)
- [Stop 7: the screen and the keyboard](#stop-7-the-screen-and-the-keyboard)
- [A map of the source](#a-map-of-the-source)
- [Try it](#try-it)

## The whole thing on one page

```text
   BIOS (stock or V32BIOS)  ─── starts ───►  the cartridge: V32DOS.c + src/*.c
                                              │
        ┌────────────────────┬───────────────┼──────────────────┬─────────────┐
        ▼                    ▼               ▼                  ▼             ▼
   file system          shell           loader            drivers        terminal
   (src/fs.c)       (src/shell.c)   (src/loader.c)   (src/driver.c)    + keyboard
   M: R: C: B: D:    internal cmds   reads a module,   BYTEADDR.SYS     (src/io.c,
   V32DFS on cards   finds files,    relocates it,     SPACESAVE.SYS     v32term)
                     batch files     calls main        V32DEV.SYS
                         │
                         └─ runs commands: files in C:\DOS, mod/*.c built as modules
```

Everything you have used is in this picture. The **cartridge** holds the kernel (the C in the top box) and, baked in as read-only files, the commands and the drive `C:`. The **memory card** holds your files. The **BIOS** is what runs first.

## Stop 1: power on

The console starts its **BIOS**. With the stock one, it shows its logo and starts the cartridge. With [V32BIOS](26-v32bios.md) there is a POST screen, a boot order and a setup utility, and V32DOS can run from inside the BIOS itself (the `B:` drive).

Before it starts V32DOS, V32BIOS leaves a message in the **last word of RAM**: the address of its read-only volume and two flags (the drive sounds are off; the BIOS booted a host disk). The stack starts from there and counts down, so nothing overwrites it, and V32DOS reads it first thing in `main`.

## Stop 2: `main` and the boot

`main` in `V32DOS.c` is short enough to read in one go. In order:

1. read the BIOS's message;
2. start the terminal (`v32term_init`) and send `printf` to it, with the output redirectable (`v32_set_stdout(dos_out_putc)`, which is what makes `>` and `|` work for every command);
3. reset the keyboard (`kbd_reset`);
4. register the drivers built into the cartridge (`drv_register_all`), the built-in commands (`sh_register`), and the table that modules call through (`mod_api_init`);
5. set up the drives (`dfs_init`: `RAM:`, `CART:`, `MEM:`, the boot device);
6. the **banner** (`dos_banner`):
   - print the version;
   - **read `CONFIG.SYS`** (`run_config`, `src/config.c`): drivers, RAM disks, the shell, `BOOT=`;
   - print the boot device and the volumes;
   - report the keyboard;
   - load the command interpreter (`sh_load_shell`);
   - warn about a locked volume;
   - run **`AUTOEXEC.BAT`**;
7. then loop for ever: poll the drivers, print the prompt, read a line, give it to the shell (`sh_typed`).

That is the boot screen of [chapter 3](03-first-boot-and-setup.md), one line of output per step. It is also why `CONFIG.SYS` comes before the banner lists the devices (a driver in it adds devices) and `AUTOEXEC.BAT` comes last.

## Stop 3: devices and the file system

A **device** is a drive: `MEM:` (and `MEM2:` ...) the card, `RAM:` ... `RAM7:` the RAM disks, `C:` the cartridge, `B:` the BIOS ROM, `DISK:` a host disk. The table has room for 26. The file system, `src/fs.c`, gives every one of them the same operations (find, open, read, write, create, delete) and keeps the **differences** in one place.

### The card: V32DFS

A memory card volume, and a RAM disk, use one format, V32DFS. Its layout, from the comment at the top of `src/fs.c`, in words:

| words | holds |
|---|---|
| 0 to 19 | the game signature, `V32DOS DISK V1`, as every Vircon32 game writes one |
| 20, 21 | the magic `V3DF` and the format version |
| 22, 23 | reserved |
| 24 on | 192 **directory entries** of 65 words: the file's full path (NUL padded), its start word, its size in words (size -1 is a directory) |
| after the directory | the files, each one **contiguous** run of words |

The directory is 192 × 65 = 12,480 words, so the data of a fresh volume starts at word 24 + 12,480 = **12,504**. You can see this in a real card: [chapter 25](25-labs.md) reads one by hand, and finds the first file at word 12,504.

Three things follow from this layout that explain behaviour you have seen:

- **A file is one run of words**, placed at the first gap that fits when it is written. That is why a volume fragments, why `DEFRAG` exists, and why `CHKDSK` can say two files overlap.
- **A file is held whole in RAM while it is open** and written back when it is closed. That is why a program that opens a file for writing and never closes it loses its data, and why a file larger than the free memory cannot be opened.
- **There are at most 192 entries**, files and directories together. A card is full when the directory is, even with free words.

### Other devices

`RAM:` is the same format in plain memory. `C:` has no directory on any medium: `dfs_mount_cart` builds its directory in RAM from a table of files baked into the program, and a file read from it is read straight from ROM data. `B:` is the same, from the BIOS's read-only volume. `DISK:` is a host disk reached through the `V32DEV` mailbox on the card ([chapter 15](15-ram-disks-and-host-disks.md)).

### The second format: bytes

A V32DFS volume in **version 2** is byte-addressed: four characters to a word, start and size counted in bytes, the directory packed as well. Everything *above* the file system keeps seeing one character per word; only the read and write functions know which format a device has. A byte-addressed volume is **locked** until its driver is on, which is the subject of Stop 6.

## Stop 4: the shell

The shell, `src/shell.c`, is `COMMAND.COM`. What a typed line does, from the comment at its top:

1. **Internal commands** run first: `CD`, `PATH`, `SET`, `EXIT` and a bare device name (`RAM:`). They change the shell's own state and have no file.
2. Otherwise the word is looked up as a **file**: `NAME.COM`, then `NAME.BAT`, in the current directory, then each directory of `PATH`, and last of all `C:\DOS`, so that an empty `PATH` cannot lose every command. A word with a drive or a path is looked for only there; one with an extension only as written.
3. A `.BAT` file runs line by line.
4. A `.COM` file is one of two kinds, told by its **first bytes**:
   - a text line `V32COM BUILTIN name`, a **stub**: the command is built into the cartridge. (These are generated at boot from a table in `src/cmdtab.c`.) `V32COM DRIVER file` is the stub that loads a driver, and `V32COM SHELL` marks `COMMAND.COM` itself;
   - the module magic: a **program**, loaded and run by the loader.

Because every command is a file found by the same search, a `TYPE.COM` on your card that comes earlier in `PATH` is used instead of the system's, and a stub named `ZAP.COM` that says `V32COM BUILTIN DEL` makes `ZAP` an alias. Nothing is special about the commands that came with the system.

At boot the shell is itself a file: `SHELL=` in `CONFIG.SYS`, else `COMMAND.COM` on the boot device, else `C:\COMMAND.COM`. Should the file be unusable, the built-in commands are called directly, so a broken card never leaves the prompt without any.

Redirection and pipes are in the shell too: it points `dos_out_putc` at a file for `>` and feeds a file to a program for `<`. A `|` is a **temporary file**: the first command runs with its output in `PIPE0.TMP` (in `%TEMP%`, else the current directory), then the second runs reading it. That is why a pipe has no concurrency, why up to four pipes fit in one line, and why a pipe's first command finishes before the second starts. A program's output goes through `os->putc`, so it follows without knowing.

## Stop 5: the program loader

A module file is code that has to run **wherever it is put**. The loader, `src/loader.c`, makes that work in three steps (this is its own comment):

1. read the header, check it, and `malloc` room for the image (code and constants) and the data (globals);
2. read the image, then **relocate**: add to each address on the module's list the distance between where the module was built to run and where it now is, the code addresses by the image's, the data addresses by the data block's;
3. run the module's global initialiser, set its `os` (data word 0) to the API table, and call `main`.

A program's memory is freed when `main` returns; a driver's stays. A module runs **on the caller's stack, in the same address space** as V32DOS. It is trusted code, not sandboxed; nothing stops a wild write. Chapter [21](21-modules-and-the-system-api.md) described the other side, the table.

## Stop 6: drivers

A **driver** is a module that registers a struct of function pointers, `struct dos_driver`. The file system and `CONFIG.SYS` reach it only through that struct, never by name, so a driver is something that is *registered*, not something `fs.c` knows about. There are room for eight.

The interesting case is `BYTEADDR.SYS`. A byte-addressed card must be recognised and its `CONFIG.SYS` read **before** any driver can load, because it is that `CONFIG.SYS` that names the driver. So V32DOS carries a **placeholder** for the driver, in `src/bootrd.c`: enough to read the volume's directory and bytes, and nothing else (no writing, no formatting). When the real `BYTEADDR.SYS` registers under the same name, it takes the placeholder's place, in the table and in every volume using it. That is the whole story of "a locked volume" and of `BYTEADDR ON`.

The reading code is one file, `mod/bya_read.h`, shared by the placeholder and the module, so they cannot disagree.

## Stop 7: the screen and the keyboard

The screen is an 80 by 24 text terminal, `v32term`, from the C library of the compiler, drawing with the BIOS font. The program does not draw characters: it writes them, and the terminal draws them once a frame.

The keyboard is the `v32kbd`: a USB keyboard that the console sees as an ordinary gamepad. Its eleven controls carry a key code in seven bits, a pressed/released flag, and a **strobe** that changes with every event so the reader can tell a new event from the old one. At most one event arrives per frame, so every key reader loops `v32term_frame` and `kbd_update`: the device is read *every* frame or events are lost. The key codes of [chapter 20](20-asm-files-keys-and-system-calls.md) (1 to 4 the arrows, 14 to 25 F1 to F12, 27 Esc) are this device's codes. With no `v32kbd` in the port, `dos_raw_key` falls back to the gamepad's on-screen keyboard, so the shell works with a plain controller.

## A map of the source

| file | lines | what is in it |
|---|---|---|
| `V32DOS.c` | 442 | `main`, the banner, the prompt, the line editor |
| `src/fs.c` | 2,877 | devices, V32DFS, the file operations, formats |
| `src/shell.c` | 1,496 | the shell, batch files, redirection, pipes |
| `src/cmds.c` | 969 | the built-in commands |
| `src/loader.c` | 921 | the module loader and the API table it hands out |
| `src/io.c` | 405 | keyboard input |
| `src/config.c` | 378 | `CONFIG.SYS` |
| `src/cmdtab.c` | 181 | the table of command files in `C:\DOS` |
| `src/driver.c` | 174 | the driver table |
| `src/bootrd.c` | 60 | the placeholder for `BYTEADDR.SYS` |
| `mod/*.c` | | every command that is a program, one file each |
| `mod/dosapi.h` | | the table `os` and every constant it uses |
| `tools/*.c` | | the host tools (`v32mem`, `v32mod`, ...) |

All of `src/*.c` is **included** into `V32DOS.c`, which is one translation unit: that is how the compiler for the console works.

## Try it

1. **Everyone.** Open `V32DOS.c` and read `main` against the boot screen of chapter 3. Match each line of the screen to a call.
2. **Students.** Why must `CONFIG.SYS` be read before the banner lists the devices? What would change if it were read after?
3. **Students.** A file is held whole in RAM while it is open. What follows for a program that copies a file larger than the free memory? (Try `COPY` of a big file to a small RAM disk.)
4. **Students.** The directory has 192 entries. Make 192 files on a RAM disk (`RAMDISK` and a `FOR` loop, [chapter 8](08-batch-files.md)) and see what happens at the next.
5. **Programmers.** Make `ZAP.COM` an alias for `DEL`, with a stub file. What does `TYPE ZAP.COM` show?
6. **Programmers.** Put a `TYPE.COM` of your own earlier in `PATH`. Which one runs?
7. **Advanced.** In `src/loader.c`, find where the relocation lists are applied. Why are there **two** lists, code and data?
8. **Maintainers.** Why does the placeholder in `src/bootrd.c` share its reading code with the module, and what would break if they were two copies?

Next: [labs](25-labs.md).

---

← [23. ZM: Zork and the Z-machine](23-zm-zork-and-the-z-machine.md) · [Index](README.md) · [25. Labs](25-labs.md) →
