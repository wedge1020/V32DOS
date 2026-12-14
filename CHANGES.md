# V32DOS changes

## Games: the system calls, BASIC's gamepad statements, tutorial chapters 23 to 26 (20261213-dev)

- **API version 20: the game calls** (`src/game.c`): `gfx_begin` / `gfx_end` (the program gets the whole screen; the text
  screen and its cursor are put back afterwards, also when a program ends without `gfx_end`), `gfx_clear`, `gfx_rect`,
  `gfx_text` (the BIOS font at any pixel, scaled), `pad` (held buttons as bits, -1 for an empty port), `pad_frames` (1 on
  the frame of the press), `sound` (a square-wave tone on 4 channels, SPU 1..4, timed in frames), `rnd`. Colours are the
  text screen's 0..15 or `DOS_RGB`. `mod/asmapi.h` regenerated: ASM knows `os_gfx_rect`, `DOS_PAD_A` ...
- **The keyboard as a pad**: the v32kbd keyboard's port reads as a gamepad (arrows/WASD, Space/Z/J = A, X/K = B, Esc/V/I = Y,
  Enter/P = START ...); `src/io.c` now keeps every key's down state. A key already down when a program starts (the Enter
  that ran it) counts as up until pressed again.
- **BASIC**: `VSYNC`, `FRAMES`, `PAD`, `PADPRESSED`, `PADHELD` (v32basic's names and button numbers), and QBasic's `STICK`
  and `STRIG` from the d-pad. docs/V32BASIC.md "Gamepads and frames".
- **Tutorial**: new chapters 23 (the game calls, `MOVE` in BASIC, ASM and C), 24 Pong, 25 Snake and 26 a scrolling
  shooter, each game written in BASIC, ASM and C (`tutorial/examples/ch2N-*`, not on the cartridge); the old chapters
  23-28 are now 27-32. `tests/examples.sh` builds and plays every example in v32sim (`tests/examples/*.cmd`, `.expect`).

## V32BASIC: DATA/READ, LINE INPUT, CONST, file I/O and more (20261213-dev)

- **New functions:** `LTRIM$`, `RTRIM$`, `HEX$`, `OCT$` (a negative number is its 16-bit two's complement down to -32768, else 32-bit), `CINT` and `CLNG`
  (QBasic rounding: halves go to the even number, `CINT(2.5)` is 2; "Overflow" outside 16 or 32 bits), `INPUT$(n)` (n keys, no echo) and `INPUT$(n, #f)`, `EOF(f)`.
  **New statements:** `SLEEP [seconds]` (0 or none: wait for a key; a key also ends a timed sleep), `MID$(a$, start[, n]) = b$`, `CONST name = expr[, ...]` (numeric or
  string; assigning to it is "Duplicate definition"), `DATA` / `READ` / `RESTORE [line]` (items numbers or quoted/unquoted strings, empty items, `'` comments, "Out of DATA";
  a `DATA` line is kept as one string by the lexer and READ scans the text of the lines, so it never lexes a line the program has not reached), `LINE INPUT ["prompt";] v$`.
- **Sequential files on V32DOS drives:** `OPEN name$ FOR INPUT|OUTPUT|APPEND AS [#]n`, `CLOSE [[#]n...]`, `PRINT #n, ...` (the screen's `PRINT` with the output redirected, so
  `;` `,` `TAB` `SPC` and number formats are the same), `WRITE #n, ...`, `INPUT #n, v...`, `LINE INPUT #n, v$`, `EOF(n)`. File numbers 1 to 8 (V32DOS has 8 open files in all). Done with the
  existing `os->fopen/fgetc/fputc/fclose/fsize` calls, one character at a time, so word-addressed, byte-addressed and compressed volumes all work the same; no API change
  (os-> API 19 as is). `APPEND` copies the old text into the new file. Files left open are closed (and written) when the program ends, stops or fails. Lines are written with LF.
  Errors: "File not found", "Bad file number", "Bad file mode", "File already open" (a used number, or the same file under two numbers), "Input past end of file", "Path not found",
  "Permission denied" (a read-only drive), "Disk full", "Disk not ready", "Too many files", "Device I/O error". The lexer also splits `PRINT#1` and `AS#1` into keyword and `#`.
- **Size** (BASIC.COM, characters = words on a word-addressed volume): 143,596 before; 150,304 after the functions, `SLEEP` and `MID$=` (+6,708); 155,436 after DATA/READ/RESTORE (+5,132);
  157,920 after `LINE INPUT` and `INPUT$` (+2,484); 159,560 after `CONST` (+1,640); **176,180 after the file statements (+16,620)**, 32,584 more in all (23%). The optimized module
  (`make opt`) is 167,564. The file piece is the one that went past the 3,000-word mark: it is eleven statements and functions (the biggest being `OPEN`) and the
  compiler's code is as verbose for the new lines as for the old ones. What could be dropped for size, if needed: the same-file-twice check in `OPEN`, `WRITE`, `INPUT$(n, #f)`. The commands on a card need about 267,000 words now (234,697 before): `SETUP /D` on a standard card still ends in the two-volume layout it chose, with the commands on the byte-addressed `MEM2:`.
- **Tests:** `tests/session20.txt` with `tests/files/FEAT.BAS` (functions, `MID$=`, DATA/READ/RESTORE, `LINE INPUT`, `INPUT$`, `CONST`, `SLEEP`: each page waits for a key, which the session types),
  `FILEIO.BAS` (a file written then read back on `RAM:` and `MEM:`: `PRINT #` zones, `WRITE #`, `APPEND`, `INPUT #` fields, `LINE INPUT #`, `EOF`, `INPUT$(n, #f)`, four files at once, a file left open at the end) and
  `LINES.TXT` (CR LF and no final line end), plus the error cases of each as one-line programs. Goldens in `tests/golden/`, `golden-rom/` and `golden-v32bios/`; every other golden changed only in
  the `DIR` listings of the card (FEAT.BAS, FILEIO.BAS, LINES.TXT: 8 files to 11) and the screens they push up. `tests/leak.sh -- "basic feat.bas < lines.txt" "basic fileio.bas < lines.txt"`
  (the keys come from the redirected file) shows no leak, and all 20 sessions pass with `HEAPCHECK=1` and with the optimized cartridge. The docs: docs/V32BASIC.md (statements, functions, a Files section, errors, limits, differences), the tutorial's chapter 16.
## The prompt: line editing, Tab completion, PROMPT, a bigger environment (20261213-dev)

- **The prompt's line editor** (`V32DOS.c`, `dos_getline`): Left/Right move in the line and typing inserts there; Delete
  deletes under the cursor; this works across the 80-column wrap (the line is drawn from a known screen cell, found with a
  probe since v32term keeps its cursor private, and redrawn from the edit on; scrolling is accounted for). The history holds
  32 commands (was 16); F3 is Up. Before, Backspace on a line that had wrapped could not go back to the first row.
- **Tab completion** (`src/shell.c`, `sh_complete`): the command word completes to an internal command, a `.COM`/`.BAT` on the
  `PATH`, in `C:\DOS` (`B:\DOS` in V32BIOS) or here, or a directory; other words to files and directories (`\` after a
  directory, a blank after a file). Several matches: the shared part; a second Tab lists them under the line and redraws.
- **The on-screen keyboard can reach all of it**: R (Ctrl) then P/N (Up/Down), B/F (Left/Right), A/E (start/end), I (Tab).
  With a v32kbd keyboard the arrows do it (Ctrl-C and the left arrow both arrive as 3; `dos_key_break` in `src/io.c` now
  tells them apart).
- **`PROMPT`** (internal, like MS-DOS: it sets the variable `PROMPT`): `$P $N $G $L $B $Q $S $$ $_ $T $D $V $A $C $F $H $E`;
  `PROMPT` alone is `$P$G` again.
- **`SET`: 64 variables, names to 31 characters** (were 16 and 11).
- `tests/session21.txt` (editing mid-line and across the wrap, history, Tab: common part, list, unique, command, directory;
  PROMPT; 40 variables and a long name), with its goldens in `golden/`, `golden-rom/`, `golden-v32bios/`. No other golden
  changed. Docs: docs/COMMAND.md ("The prompt"), USAGE.md, HELP, the cartridge's HELP.TXT, tutorial chapters 4 and 8 and the
  quick reference.

## TREE, FC, XCOPY, a heap audit and a leak check (20261213-dev)

- **New commands `TREE`, `FC` and `XCOPY`** (programs: `mod/tree.c`, `mod/fc.c`, `mod/xcopy.c`; `C:\DOS\TREE.COM`, `FC.COM`, `XCOPY.COM`, also on `B:\DOS`).
  `TREE [path] [/F]` draws the directories in ASCII line art (`+---`, `\---`, `|`; `/F` with the files). `FC [/B] [/C] [/N] file1 file2` compares
  two files (text: groups of different lines with a two-line resync; `/B`: offset and the two values in hex; errorlevel 0 same, 1 different, 2 error). `XCOPY source
  [dest] [/S] [/E] [/Y]` copies a tree (files, subdirectories, empty ones with `/E`, a question before overwriting unless `/Y`; works across word, byte and
  compressed volumes; errorlevel 0, 1 nothing found, 4 bad line or path, 5 write error). Wired in `mod/build.sh`, `src/cmdtab.c` (`DOS_PROGS` 34 to 37), `HELP`,
  the cartridge's HELP.TXT (`src/fs.c`), docs/COMMAND.md, USAGE.md and tutorial/quick-reference.md; no API change (os-> API 19 as is).
  Size: TREE.COM 6,464, FC.COM 12,124, XCOPY.COM 14,748 characters (optimized: 6,284, 11,656, 14,348): 33,336 words on a word-addressed volume,
  about a quarter of that on a byte-addressed one. `SETUP /D` on a standard 1 MB card still ends in the two-volume layout it already chose (16K word `MEM:` and a
  byte-addressed `MEM2:` with the commands: 886,848 bytes to use, the commands 234,697, 356,341 free after everything is copied, BASIC, ZM and ASM included).
  `tests/session19.txt` (TREE, TREE /F, FC same/different/`/B`/`/C`/`/N`, XCOPY `/S` `/E` `/Y`, the overwrite question, errors, and copies onto a compressed and a byte-addressed
  volume) with its goldens in `tests/golden/`, `tests/golden-rom/` and `tests/golden-v32bios/`; every other golden changed only in the `CART:` and `BIOS:` file counts
  (76 to 79, 58 to 61) and the lists of `C:\DOS`.
- **Kernel heap: `make full MALLOC=tlsf` and `HEAPCHECK=1`/`2`** (v32cc 20261213's TLSF allocator, `--malloc=tlsf`). Off by default: with the few blocks V32DOS keeps, TLSF is about 1.5% slower. `HEAPCHECK=1` reports every bad free and checks the heap after each command (`V32DOS.c` `heap_audit`); all 19 sessions pass clean with it. `HEAPCHECK=2` also poisons freed blocks (by hand only: too slow for the sessions). BUILD.md section 8.
- **`tests/leak.sh`**: types each command 1 + N times on a `HEAPCHECK=1` cart and reads the kernel's heap log with v32sim's repeatable `--dump` (20261213): reports a command that leaves heap behind. The default list of 26 commands (including TREE, FC, XCOPY, BASIC, ASM) has no leak; a planted 50-word leak is reported as 50 words per run.

## Bootstrap V32DOS-bootstrap-20261213: v32cc and v32sim 20261213-dev, v32as 20261207, v32opt 20261208

- **Bootstrap `V32DOS-bootstrap-20261213`** (replaces 20261206; 5.5 MB): v32cc 20261213-dev (opt-in `--long-long=64` and the TLSF heap; nothing V32DOS uses yet), v32as 20261207, v32sim 20261213-dev (repeatable `--dump`; `-r` with `-C` now waits at `run N`/`continue`), v32opt 20261208-dev (test-harness fix only). No grammar changed, so no flex; ComputerSoftware carried over (the v32io 20261207 patchset still matches it). `make full`, `make opt`, `make bios-opt`, `tests/run.sh` (18/18, plain and optimized cart) and `tests/run-rom.sh` (17/17) pass unchanged; CC.COM is 886,272 bytes, ASM.COM 108,892 (103,788 optimized). Re-run `make bootstrap BOOT=bootstrap/V32DOS-bootstrap-20261213.tar.gz`. Details: docs/BOOTSTRAP.md.

## SETUP defaults that fit, a byte-volume size fix, the gamepad port wording, tutorial chapters 1 to 28, and a notice of non-compliance (20261206-dev)

- **Dead workarounds removed.** `docs/V32CXX_FIXES.md` is deleted: its ten items were found with the v32c++ transpiler (1 to 5 are about it alone) and v32cc has none of them (ternary with pointer branches, a function-pointer parameter in a function-pointer member, a literal `0` as a function or data pointer, a control code in a string, `\x1234`: each compiled and checked). BASIC passes `0` to `os->set_pump` and `mod/v32dev.c` passes `0` for a request without data, instead of a null variable; README, MODULES.md and `mod/dosapi.h` no longer cite the file. `dos_hook` stays as the name of the callback type.
- **`mod/buildvas.sh` no longer probes v32cc.** The bootstrap's v32cc has the VC-12 fix (docs/V32CC-VC12.md), so the fallback that copied v32as's headers and dropped one `const` is removed. Re-run `make bootstrap BOOT=bootstrap/V32DOS-bootstrap-20261206.tar.gz` first if your `toolchain/` is older than 20261206.
- **`HELP` lists every command.** ASM, CC, ZM, SYS, SORT and MORE were missing from the list (mod/help.c). The list is longer than a screen: `HELP | MORE`.
- **Tutorial: quick reference.** `tutorial/quick-reference.md` (drives and files, every command, redirection, keys, batch files, CONFIG.SYS, the system calls most used, the host tools, messages); the index no longer calls the series a plan.
- **Fix: SETUP on a standard card.** One word-addressed volume the size of the card cannot hold the commands (234,568 words needed, 228,920 free), so `SETUP /D` and a one-volume install
  ended with "There is no room on MEM: for the commands" *after* the card was erased. Now: `SETUP /D` falls back to the layout that works, a 16K-word word-addressed `MEM:` that
  boots and a byte-addressed `MEM2:` with the rest and the commands (and says so); ENTER at "Number of volumes" takes the same defaults (after the usual "erase everything?");
  and a plan that cannot hold the commands is refused **before** anything is erased, with the remedy. A card or volume that does hold them is installed as before. (mod/setup.c,
  docs/COMMAND.md, USAGE.md.)
- **Fix: SETUP's size of a byte-addressed volume.** `units()` in `mod/setup.c` divided the words by four where a byte volume's unit is the byte, so the
  "needs" and "has" figures it compared and printed were wrong for byte volumes (the plan could be accepted or refused wrongly). It is now
  `words + 3 * count` for a byte volume. The 18 captured sessions of `tests/` pass.
- **`FREE [drive:]`** now takes a drive name (`FREE RAM:`, `FREE D:`), in the built-in (`src/cmds.c`) and in `FREE.COM` (`mod/free.c`); with no name it is
  the current drive as before. A card made earlier keeps its old `FREE.COM` (SETUP /R leaves files alone): copy `C:\DOS\FREE.COM` to its `\DOS`.
- **Fix: `v32mem insert` ruined binary files.** It stripped every carriage return unless `-b` was given, so a story file or module came out shorter and broken (Zork I: 86,268 bytes for 86,838, and ZM died at once). A file that holds a NUL byte is now inserted raw automatically; text still loses its CRs; `-b` forces raw, `-t` forces text (`tools/v32mem.c`, the usage text, docs/MODULES.md, docs/SPACESAVE.md).
- **Fix: `getchar`/`fgets` of a `CC` program ignored `<` and `|`.** The header's own comment said stdin was the keyboard or the redirected input, but `mod/inc/stdio.h` always read the keyboard, so a filter such as `TYPE F | UPPER` waited for a key. It now reads the redirected input a line at a time through `os->getline`. The Makefile's `mod/ccfiles.h` rule also lacked the `mod/inc/*.h` headers as prerequisites, so a header change was not baked in until something else changed.
- **Docs: CC.COM is 855,024 bytes** (192,529 image words) on the 20261206 bootstrap, not 734,924, and `ASM.COM` 108,892; docs/CC.md and docs/COMMAND.md say so (the compile and load timings are from the smaller build).
- **Fix: CHKDSK named the wrong addressing.** `CHKDSK MEM:` printed "byte addressed" for the word-addressed boot volume whenever BYTEADDR.SYS was loaded
  (it asked whether a driver serves the device, not what the volume is). It now says what the volume is (`mod/chkdsk.c`).
- **Tutorial, Parts VI and VII (chapters 24 to 28):** a tour of how V32DOS works, five labs with checked answers (read a card by hand, a filter, an alias, a port, a broken volume), V32BIOS with its real screens, building and adding a command to the system (tried end to end), and testing and debugging with v32sim (sessions, golden screens, breakpoints, profile).
- **Tutorial, Part V (chapters 16 to 23):** BASIC (a first program, graphics and sound with real screenshots in `tutorial/img/`, a walk through
  `NIBBLES.BAS`); assembly (`ASM HELLO.ASM`, `SAY`, then `CAT` with files, errorlevels and pipes, and the keyboard); modules and the API table with a command in C;
  `CC` on the console (options, the small C library, objects, limits); and `ZM` with Zork (getting the story, `v32mem insert -b`, SAVE and RESTORE). Every program printed in them was run.
- **Tutorial, Part IV (chapters 13 to 15):** partitions, FDISK and FORMAT, byte addressing and SpaceSave with the real numbers, RAM disks and host disks
  (including `BOOT=D:`).
- **Tutorial, Part III (chapters 9 to 12):** CONFIG.SYS, AUTOEXEC.BAT and the PATH, five complete setups, and the boot failures (locked volume, `SETUP /R`, a bad
  `SHELL=`) with the real screens.
- **Bootstrap:** v32cc `20261206` now has the VC-12 fix (`complete_qualified`), so the carried patch is no longer needed; see docs/BOOTSTRAP.md.
- **Docs: the gamepad port.** The software counts the four gamepad ports 0 to 3 and the emulator's menus 1 to 4, so the default `v32kbd` port is port 2, "Gamepad 3". README.md and
  bios/README.md said "port 3"; they now say 2 and explain the two numberings.
- **tutorial/**: a step-by-step tutorial in the style of the v32ref series, for six kinds of reader (newcomer, system builder, programmer, student, advanced
  user, maintainer). `tutorial/README.md` is the index and the 28-chapter plan; chapters 1 to 28 are written (Parts I to VII: introduction, getting it running, first boot and
  SETUP, the prompt, drives and files, many files, redirection and pipes, EDIT, batch files, boot configuration, partitions, BASIC, ASM, modules, CC, ZM, how it works, labs, V32BIOS, building, testing). Every screen in them was captured from the real system by script.
  `tools/checklinks.py` checks the links and anchors.
- **README.md**: a tongue-in-cheek notice of "non-compliance" with the operating-system age-signal laws (California, Colorado, Brazil, the US app store acts, the EU
  proposals). V32DOS asks nobody's age.

## Bootstrap V32DOS-bootstrap-20261206: v32cc, v32as, v32sim and v32opt 20261205-dev, and a v32cc fix (20261206-dev)

- **Bootstrap `V32DOS-bootstrap-20261206`** (replaces 20261125b; 5.4 MB): v32cc, v32as, v32sim and v32opt 20261205-dev (the zips of 2026-12-05; v32as's `lexer.l`
  changed, so its `gen/` was regenerated with flex 2.6.4; v32sim's is committed). ComputerSoftware is carried over: the zip uploaded with them is the stock repository
  without the v32io patchset, with the same DevelopmentTools; the v32io project's four patches applied to it give byte-identical copies of the archive's files.
  Details and the manifest: docs/BOOTSTRAP.md.
- **Fix: `make full` stopped building V32AS.COM** (`pp.c:1139: member access on incomplete type const struct srcnote`). v32as 20261205 added
  `const struct srcnote *next` inside `struct srcnote` (`inc/pp.h`), and v32cc (20261125 and 20261205 alike) leaves the const copy of a struct made inside its own body
  incomplete (`qualify()` copies the type before `layout_struct()` completes it). **docs/V32CC-VC12.md** is the request, **docs/V32CC-VC12.patch** the fix (type.c, parse_decl.c,
  v32cc.h, and `tests/c/t_selfref_const.c`; v32cc's `make check` passes with it). The bootstrap carries v32cc *with* the patch, which `tools/make-bootstrap.sh` now applies
  (`KEY*.patch` beside the zips, `-p1`; the manifest lists it). `mod/buildvas.sh` probes the compiler with a four-line program and, for a v32cc without the fix, builds from a copy
  of v32as's headers with the one word `const` dropped from that member, so V32DOS still builds from the unmodified zips.
- **Version** `20261206-dev` (DOS_VERSION, mod/dosapi.h's comment, BIOS_DATE 2026.12.06; V32BIOS stays 1.02).

## Bootstrap V32DOS-bootstrap-20261125b; a fresh tree's CC.COM was stale

- **Bootstrap `V32DOS-bootstrap-20261125b`** (replaces 20261125; 6.1 MB): v32cc 20261125-dev (`a048471f-v32cc-project.zip`: the stock-`compile`
  drop-in mode `--stock-mode`, the link's RAM check `-Wram-size`, `-Wint-conversion` (off by default), `#title`/`#version` kept in objects,
  every output in binary mode, a run of `case` labels no longer nests), v32opt 20261125-dev (`37ce7986-v32opt-project.zip`: docs and translations
  only), ComputerSoftware (`24fa8224-ComputerSoftware.zip`: the same source files, the v32io patchset applied; its MANIFEST line has a sha256 for the
  first time). v32as 20261125-release and v32sim 20261124-dev carried over (the uploaded zips are byte-identical to the ones in 20261125; no flex
  needed). v32io (20261105-dev) is not in the bootstrap and nothing V32DOS uses from it changed. `tools/make-bootstrap.sh` leaves ComputerSoftware's
  `ExtendedDevTools/` out (README stubs of v32cxx, v32lua and v32opt; the file count stays 371). No new compiler warnings in V32DOS, the kernel,
  the modules or V32BIOS. The new v32cc emits a run of `case` tests in source order (before, each run of adjacent labels was reversed), so
  `bin/V32DOS.v32`, `V32DOSOpt.v32`, `V32BIOS.v32` and CC.COM change (same size for V32BIOS); `mod/modfiles.h` and `mod/ccfiles.h` are regenerated.
- **Fix: in a fresh tree the cartridge's `C:\CC\CC.COM` was the one in the project zip, not the one just built.** The `$(CART)` recipe compiled
  `V32DOS.c` first and only then, with no `obj/mod/CC.COM` yet, ran `mod/buildcc.sh`, which rewrites `mod/ccfiles.h` (the header the kernel includes)
  too late; the C: volume appended for V32BIOS (`obj/cartvol.bin`) had the new CC.COM. With an unchanged tree and a new bootstrap, CC on the
  console was the previous v32cc: `tests/ccdiff.sh` failed LIBTEST (the case order above), the only symptom. The recipes of `$(CART)` and
  `$(OPTCART)` now build SETUP.COM and CC.COM before compiling the kernel, and the tool chain (`toolchain/bin/v32cc`, `v32as`; for
  `mod/ccfiles.h` also the v32cc and v32as sources) is a prerequisite of the kernel, `mod/modfiles.h` and `mod/ccfiles.h` (`TC_BIN`), so
  `make bootstrap` followed by `make` rebuilds them.
- **Removed: 33 empty files** left behind by patches that deleted them (BSD `patch`, on macOS, empties a deleted file unless given `-E`):
  `tests/session1..9.txt` and their goldens in `tests/golden/` and `tests/golden-v32bios/` (the 20261124 entry removed them; they came back empty,
  and `tests/run.sh` ran 27 sessions, nine of them with no commands), `src/basic.c`, `src/basgfx.c`, `src/edit.c`, `src/gfx.c`, `src/snd.c` (long moved to `mod/`) and
  `attic/byteaddr.c` (the attic is not in git: only the zip had it). `tests/run.sh` now skips an empty session file with a warning. Apply patches with `patch -p1 -E` or `git apply`.
- Checked from a fresh copy: `make bootstrap`, `make full`, `make opt bios-opt` build with no warnings; `tests/run.sh` passes 18/18 sessions with the
  stock BIOS, V32BIOS, `V32DOSOpt.v32` and `V32DOSOpt.v32` + `V32BIOSOpt.v32`; `tests/run-rom.sh` 17/17; `tests/ccdiff.sh` 9/9; `tests/asmdiff.sh` 39/39.
- Docs: docs/BOOTSTRAP.md (current archive).

## Cart-backed C: for the kernel inside V32BIOS (20261125-dev)

- **`C:` works as a read-only data store when V32BIOS boots from the memory card.** The kernel in the BIOS ROM (`-DV32DOS_ROMHOST`) has no
  modules, compiler or headers of its own, so with a cartridge in its `C:` held six stubs. `tools/mkcartvol.sh` now builds the files of `C:`
  (`\DOS`, `\CC`, `\INC`, `\GAMES`, README, CONFIG.SYS, AUTOEXEC.BAT) as a byte-addressed V32DFS volume (the format of B:), the Makefile
  appends it to the cartridge's program ROM (`datafile`) in `make cart` and `make opt`, and the kernel inside the BIOS mounts it as `C:` when the
  last word of the program ROM says `V32C` (`src/fs.c` `dfs_mount_cartrom`: `CAR_Connected`, `CAR_ProgramROMSize`). CC, V32AS, the samples and every
  command are on `C:` again after booting from MEM:. The cartridge grows by about 2.2 MB (13.2 MB with CC and V32AS baked in). Details: docs/BOOT.md.
- `tools/v32rom.c` has `-b` (the block for the end of a cartridge: header, volume, length, `V32C`, as binary words).
- **Tests:** `tests/run-rom.sh` runs the sessions with the BIOS kernel (card from `tests/mkcard-rom.sh`: a partitioned card whose settings block puts
  MEM: first; the prompt is found by address in the kernel's symbols); goldens in `tests/golden-rom/` (17 sessions; 04 needs a bigger card).
  `tests/session18.txt` lists `C:` (same text with the stock BIOS, V32BIOS booting the cartridge, and V32BIOS booting the card; sizes are in bytes there).
  `tests/run.sh` takes `V32DOS_SYM`, `V32DOS_PREPARE`, `V32DOS_GOLDEN_DIR` and `V32DOS_PROMPT_ARGS` from the environment for that. `tests/session11.txt` waits up to 3000 frames for SETUP.
  `tests/run.sh` passes in the four configurations (stock BIOS, V32BIOS, `V32DOSOpt.v32`, `V32DOSOpt.v32` + `V32BIOSOpt.v32`); `tests/run-rom.sh` 17/17.
- V32BIOS: no source changed (version stays 1.02); `make bios` links the new kernel in.

## Bootstrap V32DOS-bootstrap-20261125, TYPE and v32mem fixes

- **Bootstrap `V32DOS-bootstrap-20261125`** (replaces 20261124; 6.1 MB): v32cc 20261124-dev (`a2562a6b-v32cc-project.zip`), v32as 20261125-release (`59614eff-v32as-project.zip`; grammar changed, `gen/` regenerated with flex 2.6.4), v32opt 20261125-dev (`def40524-v32opt-project.zip`); v32sim and ComputerSoftware carried over (the v32sim zip of 20261124 is byte-identical). Checked from a fresh copy: `make bootstrap`, `make full`, `make opt bios-opt` build; `tests/run.sh` passes 26/26 sessions with the stock BIOS, V32BIOS, `V32DOSOpt.v32` and `V32DOSOpt.v32` + `V32BIOSOpt.v32`.
- **Version** `20261125-dev` (DOS_VERSION, mod/dosapi.h's comment, BIOS_DATE 2026.11.25; V32BIOS stays 1.02: no BIOS source changed).
- **Fix: `tools/bootstrap.sh`** compiles `v32ld` with `-I src/v32as/inc` (v32as 20261125-release's `ld.c` includes `portable.h`, which is in `inc/`).
- **Fix: `TYPE` swallowed blank lines** (`src/cmds.c` `cmd_type` and `mod/type.c`). CR was turned into LF first and an LF after an LF was then skipped to collapse CRLF, which also removed every blank line, in LF and in CRLF files. Now an LF is skipped only right after a CR. `tests/golden/session04.txt` and `tests/golden-v32bios/session04.txt` are regenerated: `TYPE`/`COPY` of `C:\README.TXT` now shows the blank lines between its sections (the older top lines scroll off the 24-line dump).
- **Fix: `tools/v32mem.c`** refused a compressed volume of more than 1,048,576 logical words ("more than v32mem can work on"); the window is now `WIN_WORDS` = 2M words (`#ifndef`, so `-DWIN_WORDS=...` overrides it). A 6:1 byte-addressed volume (1,223,936 words) lists, inserts and extracts.

## Bootstrap V32DOS-bootstrap-20261124

- **Bootstrap `V32DOS-bootstrap-20261124`** (replaces 20261123; 6.0 MB): v32cc 20261124-dev (`b77630d6-v32cc-project.zip`), v32sim 20261124-dev (`68254e29-v32sim-project-20261124.zip`: a zip now, `tools/make-bootstrap.sh` cuts it into `src/v32sim` like the others, its committed `gen/` used as it is), v32opt 20261124-dev (`d847c9c3-v32opt-project.zip`: liveness and code-generation fixes found with v32lua), v32as 20261121-dev re-cut from `541b2f01-v32as-project.zip` (sources unchanged, `gen/` reused: flex was not needed), ComputerSoftware carried over. flex/bison are only needed when a v32as `.l`/`.y` changes.
  Checked from a fresh copy: `make bootstrap`, `make full`, `make opt bios-opt` build; `tests/run.sh` passes 17/17 sessions with the stock BIOS, V32BIOS, `V32DOSOpt.v32` and `V32DOSOpt.v32` + `V32BIOSOpt.v32`; `tests/asmdiff.sh` and `tests/ccdiff.sh` pass.
- **Fix: the stale `tests/session1..9.txt`** (and their copies in `tests/golden/` and `tests/golden-v32bios/`) are removed. The 20261123 entry said they were renamed to `session01..09`; the old files were still there, identical to the new ones, so `tests/run.sh` ran 26 sessions (nine of them twice).
- Docs: `docs/BOOTSTRAP.md` (current archive, v32sim from a zip), `BUILD.md` section 8 (how to test the optimized cartridge and BIOS).

## 20261123-dev

- **v32sim's shared tools, finished** (v32sim's PROPOSAL-V32DOS.md, SD-1..SD-4; part of this was already in the tree and in the 20261105-dev notes below, but
  the files were still there). **Bootstrap** (SD-3): `tools/bootstrap.sh` builds the v32sim in the archive (`src/v32sim`; `V32SIM_HOME` is an optional override: a live
  checkout used instead, an error if it is not one) and builds it with its `tools/build-nogen.sh` and the stock-core tools (`packrom`, `wav2vircon`, `v32orun` with `v32peek`/`v32shot`/`v32run`/`v32prof`,
  StandardBios) with its `tools/oracle/build.sh`, as v32cxx's `tools/vircon32/build-tools.sh` does; `COMPUTERSOFTWARE=DIR` uses a checkout instead of the archive's.
  **Removed:** `tools/v32sim/build.sh` (the 20261105-dev entry said it was gone; it was not), v32cxx (v32c++, its libc, the runners it carried) from the
  bootstrap archive and from `tools/make-bootstrap.sh` (`V32DOS-bootstrap-20261123.tar.gz`, 4.8 MB; `20261122b` was 5.9 MB; v32sim stays in it, cut with its committed `gen/`: the archive is self-contained), the `toolchain/libc` link and
  `V32CXX_LIBC` in `tools/env.sh`. `toolchain/v32sim` links to the v32sim used and `tools/simtools.sh` looks there after `$V32SIM_HOME`. V32DOS compiled with `v32cc --hosted` already: v32c++ was kept
  for nothing else.
- **Tests** (SD-2): `tests/mkcmd.py` is removed (v32sim's `tools/v32sim-session.py --prompt-symbol dos_print_prompt` writes byte-identical scripts for all 17 sessions: checked,
  not only 1, 3, 5, 8, 11). **Fix:** `tests/session1..9.txt` and their goldens are `session01..09` now (`tests/sessname.sh` and the notes of 20261122-dev
  said so, but the files were not renamed: `sh tests/run.sh 4` found no file). `tests/run.sh` (a thin wrapper of `tools/v32sim-golden.sh`) and `tools/profile.py`
  (`v32sim-addrprof.py`) were that already. 17/17 sessions pass on both BIOSes, as before.
- **`tests/dev.py` and `bios/tests/hostdisk.py` use v32sim's native v32dev host** (`--v32dev-host=0=storage:IMAGE`, v32sim 20261123) instead of a second process, `v32dev.py serve`:
  the host going away, coming back and being swapped are `dev detach 0`, `dev attach 0 storage:IMG` and `dev swap 0 storage:IMG` in the running simulator. No `V32DEV_PY`,
  no v32io checkout, no 2.5 ms-a-frame pacing (`DEV_FRAME_US`; `--fast` now: 11 s instead of several minutes), no skip (status 77 only without v32sim). Every step and check is kept.
  **Fix:** three checks of `tests/dev.py` expected `DISK::` where `SYS` prints `DISK:` (they failed against `v32dev.py serve` too); 54 checks pass now. The proposal's Question
  (generalize the `Host` helper into v32sim) was answered no.
- Status pages (SD-1, SD-4): `docs/PROPOSAL-STATUS.md` has the round; VS-1..VS-8 done in v32sim and `--symbols-all` answered by v32as 20261101 were said already.
- **Version** `20261123-dev` (DOS_VERSION, mod/dosapi.h's comment, BIOS_DATE 2026.11.23). **Makefile:** `make version` prints, `make version VERSION=x` stamps (`V=x` still works; portable
  sed), `make archive` writes `../V32DOS-project-YYYYMMDD.zip` (the date of the version) and `make clean` removes `../V32DOS-project-*.zip`; `install` / `sysinstall` were there.
- Docs: README, BUILD.md, USAGE.md, docs/BOOTSTRAP.md, docs/V32DEV.md, docs/PROPOSAL-STATUS.md, tools/simtools.sh: v32sim is in the bootstrap (V32SIM_HOME optional), no v32c++ for the runners,
  the native host. (BiosSound.wav, 896 KB, is the only large WAV: left as it is.)

## 20261122-dev

- **Fix: ESC stops and leaves DEFRAG again** (on a SPACESAVE volume only Ctrl-C did). The new clearing of old data (`clear_units`, `clear_free`)
  asked only for Ctrl-C, and a stop during a move was reported as "A move failed", leaving the menu open. ESC or Ctrl-C now stops every long
  loop ("Stopped: N file(s) moved so far. Nothing is lost."), and the menu also quits on Ctrl-C (key line: `ESC/Q Quit`). `tests/session10.txt`
  quits with ESC; `tests/fragsim.sh` card 3 stops a full-screen DEFRAG of a compressed volume with ESC.
- Makefile: the headers the module build writes (`mod/modfiles.h`, `mod/modnone.h`, `mod/ccfiles.h`) are no longer prerequisites of `mod/modfiles.h`:
  every `make full` built the modules twice, and make warned of a circular dependency.
- **Build and test output fits 80 columns** (or the terminal, when narrower: `tools/cols.sh`, `tput cols` on a tty). `make` prints one kbuild-style
  line per step (`  CC      V32DOS.c -> obj/V32DOS.asm`, `  AS`, `  PACK`, `  HOSTCC`, `  OPT`, `  MODS`, `  ROMVOL`, `  LINK`) instead of the full command, and the
  module summaries of `mod/build.sh` as a table row (`  SPACESAVE.SYS drv     6033+6773 w    362+166 rel   26280 B`: `tools/modrun.sh`, which also
  runs `mod/buildcc.sh` from the Makefile; the exit status is the command's); `bios/Makefile` the same, `make -C` directory lines are off. `make V=1`
  (or `V32DOS_VERBOSE=1`) shows the full commands and tool messages as before, in bios/ and the scripts too. Errors and compiler diagnostics are
  never cut. `tools/mkrom.sh` prints `  PACK    OUT (N bytes)`; `bios/tools/embedkernel.sh` shortens v32link's line (and no longer hides v32link's exit
  status behind `tee`). The test scripts' pass/fail lines and summaries fit (`fit` of tools/cols.sh; paths moved to indented detail lines; v32frag's
  `after:` lines compacted); diffs and logs stay complete. Carts are byte-identical to before.
- **Session tests sort**: `tests/session1.txt` .. `session9.txt` are `session01.txt` .. `session09.txt`, with their goldens (`git mv`; 10..17 unchanged).
  `tests/run.sh` takes session names (`sh tests/run.sh 4 session08`, or `SESSIONS="4 8"`) and `tests/diag.sh` a number, `4`, `04` or `session04`
  (`tests/sessname.sh`).
- `mod/build.sh` writes the header to `.tmp` and puts it in place only when every module built (no v32cc in the PATH, a compile error: the old header stays). Before, such a run left an empty `mod/modfiles.h` (patch v32frag-7 shipped one; -9 restores it).
- `tools/bootstrap.sh`: no `tar --wildcards` (BSD tar on macOS has none): the archive's top directory is read and the members named exactly.
- **V32BIOS SETUP's Save keeps settings it does not know** (v32nix asked: its 32..34 would have been wiped): with a sound block on the
  card, `n` stays the larger of the old one and 18 and the unknown words are kept; numbers 0–17 V32BIOS, 18–31 reserved for it,
  32–55 v32nix / V32Firmware (docs/BOOT.md). `bios/tests/settings.sh` (headless: two SETUP Saves).
- **BOOTINFO word 1** (0x003FFFC1): the boot device (1 CART, 2 MEM, 3 BIOS, 4 DISK); word 0 is `0x4E495807` (bit 2: word 1 is there).
  Requested by v32nix. `bios/tests/trapvec.sh` checks both.
- docs/BOOT.md and CHANGES.md no longer link to PROPOSAL-V32NIX.md (not in this tree): VN-1 and VN-2 are described where they are named.
- **DEFRAG on compressed volumes** (it refused them): the V32DFS volume inside SPACESAVE scatters like any other. A copy counts once
  SPACESAVE has stored it (a full card fails the move; the old copy stays the file); the units a file leaves, and at the end the whole
  free space, are written with zeros, which gives back the room of deleted files on the card (`/Q`: "N units of old data cleared").
- Kernel API: `volume_sync` returns 1 stored / 0 not (it returned nothing), and `unit_write`/`unit_read` return 0 when a compressed volume
  could not take the data or a host disk did not answer (they said 1). Modules that ignore the result are unaffected.
- DEFRAG: "1 block = N units" moved from the legend line (where it ran into "writing") to the right of the title bar.
- `tests/fragsim.sh` card 3: DEFRAG on two scattered compressed volumes (words and bytes inside) with a deleted file's data.
- **Bootstrap `V32DOS-bootstrap-20261122b`** (20261122 is superseded): v32cc 20261122-dev (v32nix VH-1, VH-2 `__v32_data_end`, VH-5 `exit` through `SYS_exit` under a kernel) and the second v32sim 20261122-dev upload; before that, `20261122`: 20261121b with v32sim 20261122-dev (faster; tools installed under `Vircon32/v32tools/v32sim/tools`, docs/V32SIM-INSTALL-REQUEST.md, done). No flex needed (its grammar is unchanged).
- **`tools/findbios.sh`** finds the stock BIOS for every test script and `tools/profile.py`, `tests/dev.py`: `$V32DOS_BIOS`, the PATH, `toolchain/bin`, then the emulator's `/usr/local/Vircon32/Emulator/Bios` (`V32DOS_EMU`). `tools/env.sh` sets `V32DOS_BIOS` only when the toolchain has one (it used to name a missing file on a machine without the bootstrap, which made `ccdiff.sh` fail). `ccdiff.sh` and `vasdiff.sh` say so when there is no BIOS.
- `tests/vasdiff.sh` no longer needs a v32as checkout: its macro test input is kept as `tests/vas/MACRO.ASM`.
- **Version** `20261122-dev` (DOS_VERSION; `make version V=20261122-dev` also set V32BIOS's BIOS_DATE to 2026.11.22).
- **`tools/v32frag.c`** (`bin/v32frag`): scatters the files of a card or v32dev host disk image (plain or partitioned; word, byte or
  compressed volumes) for demonstrating DEFRAG, changing nothing but the files' places; checks the written file before it replaces the
  image, keeps `IMAGE.bak`, and only keeps layouts DEFRAG's own algorithm (run on the host) can finish. `-n` only looks, `--compare A B`
  checks that two images hold the same files. `tests/frag.sh` (host only) and its helper `tests/mkss.c` (makes a blank SPACESAVE volume).
- **`tools/simtools.sh`** finds v32sim's `tools/` for every script that needs them (`tests/run.sh`, `fragsim.sh`, `diag.sh`, `ccdiff.sh`,
  `vasdiff.sh`, `tools/profile.py`): `$V32SIM_HOME`, the checkout behind a (symlinked) `v32sim`, `PREFIX/Vircon32/v32tools/v32sim/tools`
  (v32sim's `sysinstall` with docs/V32SIM-INSTALL-REQUEST.md), `~/.local/lib/v32sim/tools`, the older `share/v32sim/tools`, the PATH,
  `toolchain/src/v32sim`. `tools/env.sh` sets `V32SIM_HOME` only when `toolchain/src/v32sim/tools` is there. `tests/fragsim.sh` names what it misses.
- `tools/v32mem.c`: a compressed volume of more than 1,048,576 logical words is refused instead of overrunning the window (crashed).
- Fix: `bios/tools/embedkernel.sh` packed `obj/V32BIOS.pack.xml`, left over from before `--rom-xml`; a clean tree could not build V32BIOS. It packs `obj/V32BIOS.xml` (written by v32as) now.

## 20261121b (round 11)

- **Bootstrap `V32DOS-bootstrap-20261121b`**: 20261121 plus the new v32opt. `tools/make-bootstrap.sh` now keeps the sha256 of carried-over projects (portable `sha256()`: `sha256sum` or `shasum -a 256`).
- **The opt "mismatches" (sessions 4, 8, 11) were not miscompilations.** Two were legitimate output differences (a size column padded to a different width; a BASIC `Break in line N` number) and one was a race in the test (session 8 typed before BASIC printed `going`). `tests/mask.sed` masks the padding and the line number, session 8 waits for the output. `make opt` and `make bios-opt` carts pass all sessions.
- **v32as does the ROM xml**: `%title/%version/%texture/%sound` and `--rom-xml` replace the sed/PowerShell rewriting in Makefile, Make.sh, Make.bat, bios/*. ROM definitions live in `assets/resources.inc` and `bios/assets/resources.inc` (kept in step with the directives in V32DOS.c); carts are byte-identical to before. `tools/mkrom.sh` has a third-argument mode.
- **Debugging helpers**: `tools/modsym.sh` (`--symbols --symbols-all`, optional rebasing), `tests/diag.sh` (replay a session, then `bt`, `locals`, `stats`, console), `tests/scripted.sh` with `tests/scripts/*.cmd` (EDIT, `--attrs` colours) and goldens in `tests/golden-scripts*`.
- **V32AS.COM** (`mod/vas.c`, `mod/buildvas.sh`): the real v32as hosted on the console, byte-identical with the host on 8 of 8 cases (`tests/vasdiff.sh`). ASM.COM stays (small, fast, no cart needed). V32AS.COM runs from the cart (`C:\CC\V32AS.COM`, `V32AS.BAT`); not in V32BIOS's `B:`.
- **CC.COM**: a header-only C library (`C:\INC` string, ctype, assert, stdlib, stdio), `-c` and object files (`X.V32O`), several sources mixed with objects; samples libtest.c, objmain.c, objutil.c. Hosted ISO programs are not done.
- **Shell**: `IF /I`, `%CD%`, `FOR /L`; FIND takes several files. **Tests**: sessions 15 (V32AS/CC objects), 16 (BASIC), 17 (shell) for both BIOSes; the one line `CART: ... 61 file(s)` is now `76 file(s)`; the cart grew from 7.5 MB to 10.7 MB. `tools/v32mem.c:794` warning fixed.
- Compression choices: a note only (compression-choices.md), nothing implemented.

## 20261115 (CC; `DOS_VERSION` not bumped, still 20261109)

- **CC, the C compiler on the console** (`mod/cc.c`; docs/CC.md, docs/COMMAND.md "ASM and CC"): `CC [-o FILE] [-S] [-I DIR] [-D NAME[=VAL]] [-d] [-a N] [-v] [-k] FILE.C [FILE.C ...]`
  compiles module-style C (no C library; `#include "dosmod.h"`, everything through the `os` table) with v32cc itself, runs `ASM -p` on the result and writes `FILE.COM`
  (`.SYS` with `-d`) next to the first source; several sources are linked into one program. A compile error prints v32cc's messages, writes nothing, leaves an existing
  `FILE.COM` alone and sets errorlevel 1; success prints `FILE.COM written`, errorlevel 0. Not supported: the C library, `-c`/object files/archives, ISO hosted programs.
  `C:\CC\CC.COM` (734,924 bytes; 164,899 image words) is started by `C:\DOS\CC.BAT` (`@C:\CC\CC.COM %*`), so `COPY C:\DOS\*.COM` and SETUP keep working; it needs a
  byte-addressed or SPACESAVE volume to be copied to a card. Headers in `C:\INC`, samples HELLO.C VER.C CLS.C TABLES.C API.C in `C:\CC`. Not in V32BIOS's `B:` (it does not fit
  the ROM window); SETUP does not install it. On V32DOS (60 frames/s): loading 173 frames (2.9 s); `CC CLS.C` 4.6 s, `CC HELLO.C` 4.8 s, `CC DIR.C` (305 lines) 6.6 s;
  heap high-water 189 K words (hello), 467 K (dir).
- **ASM.COM reads the compiler's assembly** (docs/ASM-NOTES.md): `.local` labels, `label+N` / `label-N`, `%ifdef` / `%ifndef` / `%else` / `%endif`, `datasym` and `__data_base+N`
  (data relocations), the `__v32mod_end` data-size sentinel. Errorlevel 1 on any failure (nothing written), 0 on success. Module limit 524,288 words (65,536 when memory is short).
  Its output is byte-identical to the host `v32mod`'s for all 36 modules of the tree (`tests/asmdiff.sh`).
- **Module API 19** (`DOSAPI_VERSION`; docs/MODULES.md): `int (*exec)(char *line)` runs a command line as if typed and returns the errorlevel it left; the caller's args and
  errorlevel are preserved. `MOD_MAX_WORDS` = 524,288, the loader's limit on a module's image and on its data (was 65,536). `DOSAPI_MIN_VERSION` stays 15. Every module is
  re-stamped 19, `mod/modfiles.h` regenerated.
- **Tools**: `tools/v32mod.c` `-A file.asm` (pack an assembly already written by `v32cc --pic-data`, data size from the `.sym` file); `mod/buildcc.sh` builds `obj/mod/CC.COM` from the
  unmodified `toolchain/src/v32cc` sources plus `mod/cc.c` and writes `mod/ccfiles.h` (CC.COM, headers and samples packed for the cartridge); `make cc`. `mod/ccnone.h` is the empty
  version for the kernel inside V32BIOS; `bios/tools/stageromvol.py` leaves CC.COM out of the ROM volume.
- **Tests**: `tests/session14.txt` with goldens for both BIOSes; `tests/asmdiff.sh` (39 checks); `tests/ccdiff.sh` (8 programs, CC on the console against the host tools,
  byte-identical). In the goldens of sessions 1-13 the one line `CART: cartridge, read-only, 50 file(s)` became `61 file(s)`; nothing else changed. `bin/V32DOS.v32` grew from
  3,543,968 to about 7.4 MB.
- **New files**: `mod/cc.c`, `mod/buildcc.sh`, `mod/ccfiles.h`, `mod/ccnone.h`, `examples/api.c`, `tests/reloc.c`, `tests/session14.txt`, `tests/golden/session14.txt`,
  `tests/golden-v32bios/session14.txt`, `tests/asmdiff.sh`, `tests/ccdiff.sh`, `docs/CC.md`, `docs/ASM-NOTES.md`. **Changed**: `src/loader.c`, `src/fs.c`, `V32DOS.c`, `mod/dosapi.h`,
  `mod/asm.c`, `mod/asmapi.h`, `mod/modfiles.h`, `examples/asmhost.c`, `tools/v32mod.c`, `Makefile`, `bios/tools/stageromvol.py`, docs/COMMAND.md, docs/MODULES.md.
- **Independent check** (docs/CC.md): a fresh build from the archive and the bootstrap; four findings fixed (CC's name buffers, `os->exec`'s line length and
  the caller's Ctrl-C flag and pump hook, ASM ignoring a failed write), one documented (`exec` and nested pipes). The optimized cart fails sessions 4, 8, 11 as before.
- Checked: `tests/run.sh` 14/14 with the stock BIOS and with V32BIOS, `tests/asmdiff.sh` 39/39, `tests/ccdiff.sh` 8/8. No upstream (v32cc, v32as, v32sim, v32opt) change is needed.

## 20261109 (bootstrap)
- **Bootstrap `V32DOS-bootstrap-20261109`** (replaces 20261106): v32cc, v32as, v32cxx, v32opt and v32sim re-cut from the 2026-11-09 project zips; ComputerSoftware
  carried over. v32sim's grammars changed, so its `gen/` was regenerated with flex 2.6.4 (built from the tarball); v32as's was reused.
- **`tools/v32as/build.sh`** compiles every `src/*.c` except `ld.c` instead of a fixed list: v32as 2026-11-09 added `src/buildscript.c` (`--rom-xml`, `%title`/`%texture`
  directives), and the fixed list failed at link time with undefined `bs_*` symbols.
- Checked on a fresh build: `make bootstrap`, `make full` (cart, modules, V32BIOS), `make opt bios-opt`; `tests/run.sh` 13/13 with the stock BIOS and with V32BIOS.
  The optimized cart (`bin/V32DOSOpt.v32`) fails sessions 4, 8, 11 exactly as it did with the 20261106 bootstrap: sessions 4 and 11 differ in the width of a
  directory column (`TYPE.COM` size), session 8 prints the BASIC loop's first line before the break; the goldens are cut from the plain build.
  V32DOS does not use the new v32as ROM directives or `--build-scripts` yet.

## 20261107
- **V32BIOS fault vector** (`bios/src/error.c`, `boot.c`; docs/BOOT.md "The fault vector"; test cart `bios/tests/carts/trapvec.c`): a program that sets `TRAP_VECTOR` /
  `TRAP_STACK` gets hardware errors handed to it; without them nothing changes. `boot_handoff` writes the capability word `0x4E495801` at 0x003FFFC0.
- **Partition type 4 = v32nix volume** (requested by v32nix as VN-1, 2026-11-07; docs/BOOT.md): `PART_NIX`; FDISK P/D offer `N` (a v32nix volume), T shows it;
  `v32mem partition card 64K,%32K,*`; the kernel's `partition` / `disk_partition` take `mode[i]` 3 (cleared, not formatted, no drive letter);
  V32DFS volumes overlapping one are not mounted. Test: `tests/session12.txt`; goldens of sessions 3 and 4 regenerated (one new help line).
- **v32nix patch, integration (v32dos-v32nix2)**: `tests/session13.txt` (a card with a v32nix volume alone: no `MEM:`), `tests/nixpart.sh` (`v32mem` `%SIZE`, no emulator),
  `bios/tests/trapvec.sh` (the fault vector, self-checking), the V32BIOS goldens (`tests/golden-v32bios/`: sessions 3, 4 changed, 12, 13 new); docs/BOOT.md (types 5 and up free,
  overlap rule for types 2..4, BOOTINFO word 0 wherever RAM is said to be zeroed, the trap cells and the stack), `bios/docs/BOOT.md`, `bios/README.md`, MODULES.md (`mode[i]` 3), COMMAND.md (FDISK `N`),
  BUILD.md; `CARD_PART_NIX` in `bios/inc/defines.h`; the stale "make asmapi" in `tools/mkasmapi.sh`. Open: the trap cells and a deep stack (v32nix's VN-2, the fault vector: since delivered, docs/BOOT.md "The fault vector").
- **v32nix patch 3 (v32dos-v32nix3): the fault vector needs a key.** The trap cells share the top of RAM with every program's stack; a program that never arms the
  vector but has a deep stack left junk in `TRAP_VECTOR`, and the BIOS called it instead of showing the error screen. Now the vector counts only with `TRAP_KEY`
  (0x003FFFEC) = `TRAP_VECTOR` XOR 0x4E495846, and BOOTINFO word 0 is `0x4E495803` (bit 1: key required). `bios/tests/carts/trapdeep.c`, `trapvec.sh` (10 checks).

- **Version** `20261107` (DOS_VERSION; BIOS_DATE 2026.11.07), **module API 18** (`DOSAPI_VERSION`; `PART_NIX` and `mode[i]` 3, docs/MODULES.md): every module is re-stamped, `mod/modfiles.h` regenerated.
- **Partition type 4 confirmed** as the v32nix volume. `v32mem parts` says "table entry N" and gives each V32DFS volume its `MEMn:` name with the `-p N` that selects it.

## 20261105-dev
- **Version** `20261105-dev` (DOS_VERSION; `make version V=20261105-dev` also sets V32BIOS's BIOS_DATE to 2026.11.05 and the date in its
  ID string; BIOS_VERSION stays 1.02). `make version` accepts the old forms too (`V=today`, `V=2026.11.05`, `BV=`).
- **Tests use v32sim's tools** (SD-2): `tests/run.sh` is a thin wrapper of `tools/v32sim-golden.sh`; `tests/mkcmd.py` is gone (the
  session generator is `tools/v32sim-session.py`, byte-identical output); masks are `tests/mask.sed`, the card is `tests/mkcard.sh`.
  The version line is masked, so `make version` no longer invalidates `tests/golden*`. Needs `V32SIM_HOME` (`tools/env.sh` sets it).
  Checked: 11/11 sessions pass on a fresh build with the stock BIOS.
- **`tools/profile.py`** splits its profile with v32sim's `tools/v32sim-addrprof.py` (same numbers as before: `basic` = 71,243,365
  instructions, module 57,436,925, kernel 13,770,316, bios 36,124).
- **Bootstrap** (SD-3): `tools/bootstrap.sh` builds v32sim with its `tools/build-nogen.sh` and packrom/wav2vircon/v32peek/v32shot with its
  `tools/oracle/build.sh`; `tools/v32sim/build.sh` is gone. `v32run` is no longer installed (v32sim runs carts).
- **Makefile**: `install` (tools to ~/bin, carts to ~/share/V32DOS) and `sysinstall` (PREFIX/DESTDIR), with `uninstall`/`sysuninstall`.
- Status pages (SD-1, SD-4): VS-1..VS-8 and the `--symbols-all` question are marked answered.
- Open: generalize `tests/dev.py`'s `Host` helper into a v32sim module (v32sim step).
