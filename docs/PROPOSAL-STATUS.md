# Status of the proposals (updated 2026-11-23, thirteenth round: v32sim's shared tools; V32DOS 20261123-dev)

V32DOS builds against v32cc 20261025-dev (the copy with the VC-11 header fix) and the v32as/v32ld of the same day (cart, 31 modules, BIOS in C, bootsim): all tests pass. Every request to v32cc, v32as and v32sim is closed.

## v32cc (`V32CC-PROPOSAL.md`)
| # | status | checked how |
|---|---|---|
| VC-1 `#sound`/`#texture` ids | **done** (index per kind, in order) | two sounds + two textures: ids 0, 1 |
| VC-2 converted names in the xml | **done**; default xml names `x.vtex`/`x.vsnd` *beside the xml*; `--rom-xml-ext` keeps the source directory | both forms written |
| VC-3 data relocations | **done** (`--pic-data`; `v32as -r` gives `,C` / `,D`) | V32DOS module `byteaddr` correct |
| VC-4 undeclared callee | **done** (`implicit-function` warning with line) | |
| VC-5 `-E` | **done** | |
| VC-6 retiring `<v32libc.c>` | **done, V32DOS has switched** (`v32cc --hosted`; `<v32term.h>`, `<stdio.h>`, ...) | all builds with no warnings; `tests/run.sh` passes |
| VC-7 compat switch | **done** (`--target-compat=v32cxx`) | |
| VC-8 what survives | **done** (`--print-kept`, `-k 'PREFIX*'`) | |
| VC-9 heap statistics | **done**: `v32_heap_info(start, end, used, free, largest)` in `<stdlib.h>` | `MEM` prints the same figures as the workaround did |
| VC-10 include paths | **done**: v32cc canonicalises include paths, so `toolchain/bin/v32cc` is a plain copy | `--hosted` build with a copied v32cc: no "duplicate definition" |
| VC-11 headers matched by name below `/include/v32cc/` or `/inc/` | **done** in the maintainer's copy (`header_key()`/`same_source()` in `link.c`, absolute `exe_dir`); `docs/V32CC-VC11.md` is the patch that was sent | `tests/sysinstall.py` passes with it |
| VC-12 `const` copy of a struct made in its own body stays incomplete | **requested 2026-12-06**: `V32CC-VC12.md`, `V32CC-VC12.patch`; V32DOS carries the patch in the bootstrap 20261206 (the fallback in `mod/buildvas.sh` is gone: v32cc has had no release, so there is no older copy to support) | `make full`, `tests/run.sh` 18/18 with it; v32cc `make check` passes with it |

## v32as / v32ld (`V32AS-PROPOSAL.md`): VA-1..VA-5 done
VA-1 data relocation kind, VA-2 `-C --map`, VA-3 `v32ld -R` (partial link), VA-4 C-line notes after errors, VA-5 the `-r` format specified.
`v32mod` compiles each module once (`--pic-data`). **`--symbols-all`** lists `%define global_NAME` variables as kind `V` and every `DATASYM+N` reference as `N,DATASYM+N,V` (v32as README). V32DOS uses it in `tools/modsym.sh` since the eleventh round.

## v32sim (`V32SIM-PROPOSAL.md`): VS-1..VS-8 done
| # | what it became |
|---|---|
| VS-1 symbols | names in `print`, `display`, `watch`, `expect`, `x`, `break`, `--dump`; from `NAME.asm.sym` or `%define global_NAME`; `--symbol-file=FILE`; new `x` command |
| VS-2 `run N` / `wait N` | continues N frames from now |
| VS-3 `until` | `until "TEXT" [timeout N] [rows N]`, `^`/`$` anchor to a row; screen must change after the command; default timeout 3600 frames |
| VS-4 `--batch` / `-q` | stdout holds only what the script asked for; acknowledgements and diagnostics on stderr |
| VS-5 `expect`, exit codes | `expect` value check or `expect console "TEXT"`; `quit N`; batch exit 1 = expect failed/until timed out, 4 = parse error; first failure ends a batch run |
| VS-6 `console FILE` | screen to file; `--attrs[=fg\|bg\|all]` appends colour grids as hex digits |
| VS-7 `--profile-by=function` | aggregates over debug labels (module code, loaded at run time, has none: use the default per-address profile) |
| VS-8 signed watch | `watch/d [neg] < 0` |

Notes: `[name]` reads the word at the symbol's address (use `[[ptr]]` for a pointer); quoted strings are verbatim (write `"A:\>$"` with one backslash); a batch run with no `-r` ends at the end of its input. A trailing blank of a screen row is not part of it: wait for `MEM2: ?`, not `MEM2: ? `.

**Checked with the stock DevTools (20261026-dev v32sim):** the stock `compile`, `assemble` and `packrom` were built from the ComputerSoftware sources (SDL is only used there for the program's own directory, so a three-line stub header stands in for it); `tests/run_tests.sh <toolchain> <v32io>`: **11 passed, 0 failed**: v32dev suite 41 checks, v32kbd, disassembly, text console, memory card persistence. The 4 v32kbd failures of the earlier round came from the wrapper-built test cartridge, not from v32sim. The "Killed" line in the output is the persistence test's own timeout.

## V32DOS `tests/` on v32sim scripting
`tests/run.sh` is a thin wrapper of v32sim's `tools/v32sim-golden.sh` (`v32sim -q --batch -x`, stdout not filtered); the script is written by v32sim's `tools/v32sim-session.py` (`tests/mkcmd.py` is gone: its output was byte-identical for all 17 sessions).
* **A command is done when the shell prints its prompt again.** The script sets `break dos_print_prompt` (symbol from `obj/v32dos.asm.sym`, `--symbol-file`) and `continue`s to it. Waiting for screen text (`until "\>$"`) was tried first and is **not reliable**: earlier `MEM:\>` rows stay on the screen, and `until` only needs *some* change (the cursor blinks), so it ended at once.
* A command that asks something waits for its text: `{(Y/N)?$}format ram:`, `{Format complete}y`; the breakpoint is removed meanwhile and set again after. `~keys` types without the Enter, for programs that read single keys (FDISK).
* `=TEXT` lines check the screen (`expect console`); a failed check or an `until` that times out is exit status 1 with a diagnostic naming the text, the frame limit (`MAXFRAMES`, default 40000) is status 2.
* Sessions: `session01` (the basics), `session02` (batch features, redirection, pipes, filters), `session03` (FDISK `P` with 8 volumes), `session04` (a compressed word volume and a compressed byte-addressed volume: copy in, read back, run from them, `SPACESAVE` figures), and since then up to `session17`. Goldens for the stock BIOS (`tests/golden`) and V32BIOS (`tests/golden-v32bios`).
* `tests/dev.py` drives v32sim from Python for the host disk, with v32sim's native v32dev host (`--v32dev-host=0=storage:IMAGE`; the host's coming and going are `dev detach 0` / `dev attach 0 storage:IMG` / `dev swap 0 storage:IMG`): `python3 tests/dev.py [CART [BIOS]]`, 54 checks (18 when it ran `v32dev.py serve`), no v32io needed. `bios/tests/hostdisk.py` the same for V32BIOS.

## Batch language and the rest of the DOS features (sixth round, done)
Everything COMMAND.md and V32DEV.md listed as "not done" is done, except what is deliberately left out (below). Checked by `tests/run.sh` and `tests/dev.py`.

| item | what it is now |
|---|---|
| `%ERRORLEVEL%` | expanded like any variable; `ECHO`, `SET`, `PATH` no longer clear the status, so `ECHO %ERRORLEVEL%` shows it. `DIR` sets 1 when it finds nothing |
| `SHIFT` | removes `%1` |
| `CALL :label args` | a subroutine of the same file with its own `%1..%9`; `GOTO :EOF` returns (uses one of the 8 nesting levels) |
| `FOR %%v IN (set) DO cmd` | blanks/commas/semicolons, wildcards (up to 32 names per item, directory part kept); also at the prompt as `FOR %v ...` |
| redirection and pipes | `>`, `>>`, `<`, `\|`, `> NUL`; one output/input hook (`dos_out_putc`, `dos_raw_key`) so built-ins, `printf` and modules follow it; a pipe is two steps through `%TEMP%\PIPEn.TMP`; prompt lines are expanded (`%NAME%`) too |
| filters | `FIND [/V /I /C /N]`, `SORT [/R]`, `MORE` (modules; API 12: `stdin_redirected`, `output_is_screen`, `getkey_tty`; `getline` returns -1 at the end of redirected input) |
| DISK: as an install source | `SETUP /S:D:` (any device with `\DOS\*.COM`); with `SHELL=`/`PATH` the shell can run from a host disk too |
| hot swap | the driver notes a new host session (swapped image, host back) and the prompt remounts the disk by itself (`struct dos_driver.poll`, called before each prompt) |
| card volumes | 8 instead of 4: `MEM5:`..`MEM8:` (devices 18-21, `DOS_VOLUMES` 8, `DOS_VOL_DEV(i)`), FDISK/SETUP/BYTEADDR follow; tested with an 8-volume card |
| files open at once | 4 -> 8 (a batch file, a redirection and the command's own files) |

Deliberately not done, and why: byte-mode block channels (one byte per word: plain files, no file system for them in V32DOS, a V32DFS volume does not fit eight bits), serial/pipe/socket channels (no serial console by design). Both are written down in `docs/V32DEV.md`.

## Speed of copying onto compressed and byte-addressed volumes (seventh round, done)
Measured with v32sim's per-address profile (module code is loaded at run time and has no labels, so the profile was grouped by address ranges and matched to the loops): copying the 37 command files (310,000 words) of `C:\DOS` onto a `FORMAT MEM2: /S` volume took **307M instructions; it takes 210M now** (plain volume: 65M before, 54M now). Where it went and what was done:

| cost | fix |
|---|---|
| every write smaller than a block (256 words) decoded the block, patched it and compressed it again; the directory (192 entries) is written back after every file | `ss_core.h`: a 4-block write-back cache. A block is compressed when it is pushed out, at file close and before each prompt (`layer_sync`, `poll`); a write that changes nothing marks nothing dirty, so rewriting an unchanged block costs a decode, not a compression |
| the whole directory (12,672 words) was packed and written for every file | `dfs_write_dir` keeps a sum of every entry as it is on the device and writes only the first..last changed entries; a driver may supply `write_entry` (BYTEADDR does: one entry packed instead of 192) |
| LZ search: function call per hashed byte, a full compare for every chain candidate | hash insertion in place, a candidate that cannot beat the best match is turned down by one byte compared, the search stops at the longest possible match. **Same output** as before (the ratio on the module files stays 2.46:1; volumes made earlier read as before) |
| chain length | 16 kept: 8 saves 2% of the time and costs 2% of the ratio, not worth it |

What is left is the LZ search itself on 32-bit code words (1024 bytes a block, about 100 instructions a byte position). See "Compression decision" in the eleventh round below. Also changed: a write that fails because the host disk did not answer says so (`The disk did not answer`) instead of `Disk full`. API version 13: `layer_sync`, `write_entry` (docs/MODULES.md). Tests: `sstest` (random mixed writes against a reference, the card filling, reopen) passes; a copy that overflows an /S6 volume gives `Disk full` and the volume stays usable.

## Effects on V32DOS (earlier rounds)
* `tools/mkrom.sh` and the Makefile/`Make.sh` pass `--rom-xml-ext` when the compiler has it.
* `v32mod` uses the single-compile method (old one in `attic/v32mod-double-compile.c`).
* The bootstrap links `inc/` (v32cc's headers moved from `include/`) and copies `v32cc` again.
* `v32dos.c`, `examples/bootsim.c`: hosted headers instead of `<v32libc.c>`; `main` calls `v32_stdio_terminal()` (and `v32_set_stdout(dos_out_putc)`); `--hosted`, no `V32CXX_LIBC` (Makefile, `Make.sh`, `Make.bat`). Stock `<misc.h>` must not be included with `--hosted`.
* macOS: `sed -E` instead of `\|` in `tools/mkrom.sh` and `tests/run.sh`; no `memrchr` in `tools/v32mod.c`.
* Bootstrap archive: **`v32dos-bootstrap-20261026b`** (v32cc with VC-11, v32as, v32sim 20261026-dev, v32cxx, the stock ComputerSoftware sources); built from scratch and checked: `make bootstrap`, `make full`, all four sessions pass; needs no flex.

## What is left (as of the seventh round; items 1-3 were done in the eleventh)
1. More sessions: EDIT, BASIC, a module that needs `--attrs` colours.
2. Optional: use `--symbols-all` (kind `V`) in V32DOS's debugging helpers; the module build does not depend on `mod/ss_core.h` (touch `mod/spacesave.c` after editing it).
3. Ideas, not asked for: `IF` with `/I`, `%CD%`, `FOR /L`, `FIND` over several files, a word-aligned LZ search for faster compression of code.

## Eighth round (2026-10-26)

- **Optimized builds are back**, with the default (enhanced) v32cc output and no `--standard`: the v32opt that scopes `.local` labels per function (`23ff3860`) handles it. `make opt` (bin/v32dosOpt.v32) and `make bios-opt` (bin/V32BIOSOpt.v32) run v32opt (`OPT=-O2` by default; `-O1/-O3/-Os` work) over the kernel and the 28 modules. v32opt is part of bootstrap `20261026c`. All five test sessions pass on plain and optimized carts, with the stock BIOS and with V32BIOS.
- **Key repeat**: not a v32io or emulator defect; v32kbd reports only presses and releases (v32io's README: "Automatic key repeat is still never reported"). V32DOS now makes the repeats itself (24 frames, then every 3; `src/io.c`). `tests/session05.txt` (`@hold KEY FRAMES`) covers it.
- `B:\EXAMPLES\BAS|ASM` in the V32BIOS ROM volume (90% window guard); macOS `obj/v32mem` link failure fixed defensively.
- SPACESAVE's status line flushes its cache first, so its figures do not depend on idle timing; `tests/run.sh` masks the "N% full, now R:1" figures (they follow the size of the .COM files a session copies, which differ in optimized builds).
- Still open: the compiler on V32DOS (measure compile time; teach ASM.COM the v32cc module conventions; link v32cc in as `CC`), awaiting a decision.

## Ninth round (2026-11-09): bootstrap re-cut

- Bootstrap **`V32DOS-bootstrap-20261109`** (v32cc, v32opt, v32sim, v32cxx 20261109-dev; v32as of 2026-11-09; ComputerSoftware carried over). `make bootstrap`, `make full`, `make opt bios-opt` build clean; `tests/run.sh` 13/13 with the stock BIOS and with V32BIOS.
- `tools/v32as/build.sh` now compiles all of `src/*.c` except `ld.c` (v32as added `src/buildscript.c`).
- The optimized cart fails sessions 4, 8 and 11 against the plain-build goldens, identically with the 20261106 bootstrap (so not caused by the new tools): a column width in a directory listing and one BASIC output line.
- New upstream features not yet used by V32DOS: v32as `%title/%version/%texture/%sound`, `--rom-xml`, `--build-scripts`; v32sim stack debugging (`bt`, `break FILE:LINE`, `locals`, `tools/v32mkcart.sh -O`), native v32dev host, perf counters (`stats`), `--gpu-trace`.

## Tenth round (2026-11-21): bootstrap re-cut

- Bootstrap **`V32DOS-bootstrap-20261121`**: v32cc 20261121-dev and v32as 2026-11-21 re-cut from new zips; v32opt, v32sim, v32cxx (20261109) and ComputerSoftware carried over. v32as's `lexer.l` changed, so its `gen/` was regenerated with flex 2.6.4 (built from the tarball; `parser.y` unchanged).
- **v32cc 20261121-dev** (VI-1..VI-3 from v32nix), libc only: `mkfifo` is a real syscall (77); new `<sys/file.h>` with `flock` (78); `fcntl` record locks (`struct flock`) and `lockf` in `<unistd.h>`; without kernel support `flock`/`lockf` fail with ENOSYS. Compiler and linker output for V32DOS unchanged.
- **v32as 2026-11-21** (VA-7, VA-8, VA-9, VA-11; VA-10 skipped upstream), a memory round: `.local` names kept only for `-g`/`--symbols`, arrays sized from the input, the last input's binary output streamed as the preprocessor emits it, `--stats` prints v32as's own heap high-water (`src/heapstat.c`). Output byte-identical. `tools/v32as/build.sh` picks up `heapstat.c` through its `src/*.c` glob.
- Checked: v32as suite 296/296 + 87/87 ROM tests; v32cc `make check` (stages 135, hints 104, debuginfo 197, mancheck 20, coverage, linkerr, symlinks) and `make test` 226/226, all passing. From a clean unpack: `make bootstrap` (46 s), `make full`, `tests/run.sh` 14/14 with the stock BIOS and with V32BIOS, `tests/asmdiff.sh` 39/39, `tests/ccdiff.sh` 8/8. One stale `-Wformat-truncation` warning in `tools/v32mem.c:794`.
- Not re-checked: `make opt`/`make bios-opt` (the optimized-cart mismatches in sessions 4, 8, 11 are still open), `tests/dev.py`, macOS, `Make.bat`.
- `tools/make-bootstrap.sh` writes carried-over projects into `MANIFEST.txt` without their sha256; the v32sim, v32cxx and v32opt hashes were restored by hand. The script should keep them itself.

## Eleventh round (2026-11-21/22): bootstrap 20261121b, opt mismatches, V32AS, CC library and objects; version 20261122-dev

- Bootstrap **`V32DOS-bootstrap-20261121b`**: 20261121 plus the new v32opt (`ae218abf-v32opt-project.zip`). `tools/make-bootstrap.sh` now keeps the sha256 and zip name of carried-over projects (portable `sha256sum`/`shasum -a 256`).
- **Opt mismatches (sessions 4, 8, 11): no v32opt bug.** Two were legitimate output differences (padding width of a size column; the line number in `Break in line N`), masked in `tests/mask.sed`; one was a test race (session 8 typed before BASIC printed). `make opt` and `make bios-opt` carts pass 17/17 sessions.
- **v32as features in use**: `%title/%version/%texture/%sound` and `--rom-xml` replace the sed/PowerShell xml rewriting in Makefile, Make.sh, Make.bat and bios/* (carts byte-identical). ROM definitions live in `assets/resources.inc` and `bios/assets/resources.inc`, which must be kept in step with the directives in V32DOS.c / V32BIOS.c. `--symbols-all` in `tools/modsym.sh`; v32sim `bt`, `locals`, `stats` in `tests/diag.sh` (replays a failed session; `tests/run.sh` points to it), `tests/scripted.sh` with `tests/scripts/*.cmd`. `--build-scripts` not adopted (the Make.* files were adapted by hand).
- **ASM vs v32as**: ASM.COM (`mod/asm.c`) is V32DOS's own small module assembler, byte-identical with the host `v32mod` (39 checks); it stays. **V32AS.COM** (`mod/vas.c`, `mod/buildvas.sh`) is the real v32as hosted on the console, byte-identical with the host on 8/8 cases (`tests/vasdiff.sh`); it runs from the cart only (`C:\CC\V32AS.COM`, `V32AS.BAT`), it does not fit the memory card or V32BIOS's `B:`. Sizes, heap and I/O in docs/ASM-NOTES.md.
- **CC.COM**: header-only C library in `C:\INC` (string, ctype, assert, stdlib, stdio), `-c` and object files (`X.V32O`), several sources mixed with objects; samples libtest.c, objmain.c, objutil.c (docs/CC.md). Hosted ISO programs remain.
- **Shell**: `IF /I`, `%CD%`, `FOR /L`, FIND over several files (docs/COMMAND.md). Tests: sessions 15 (V32AS/CC objects), 16 (BASIC), 17 (shell) for both BIOSes; scripted EDIT and `--attrs` colour tests. `tools/v32mem.c:794` warning fixed.
- Checked: `tests/run.sh` 17/17 on four configurations (plain and opt cart, stock BIOS and V32BIOS), `tests/scripted.sh` 2/2 on both BIOSes and the opt cart, `tests/asmdiff.sh` 39/39, `tests/ccdiff.sh` 9/9, `tests/vasdiff.sh` 8/8. Not run: macOS (scripts only `sh -n` checked; the BSD `tar --exclude`, the awk/sed in `tools/modsym.sh`, `shasum` and `mktemp` fallbacks are untested there), Windows (`Make.bat`), `tests/dev.py`.
- Cart now 10.7 MB (was 7.5 MB); `CART:` listing 76 files (was 61).
- **20261122-dev**: `make version V=20261122-dev` (DOS_VERSION; BIOS_DATE 2026.11.22). Fix found on a clean build: `bios/tools/embedkernel.sh` packed a stale `obj/V32BIOS.pack.xml` left from before `--rom-xml`, so a clean tree could not build V32BIOS; it packs `obj/V32BIOS.xml` now.
- **Compression decision** (no released images, so the on-disk format may change): recommended direction is a word-unit LZ for code blocks (storage mode 2): search on word boundaries and code tokens in words (8-bit distance covers the 256-word block, 8-bit length), keeping the byte LZ for text blocks (mode 1), plus a fast path for zero and repeated words. Not built: first prototype it on the host over the 37 `C:\DOS` files and adopt it if the ratio loss is no more than about 5%; otherwise keep the current encoder and add only the fast path. Options and trade-offs: `docs/compression-choices.md`.
- Still open: prototype and measure the compression change; hosted ISO programs in CC.COM; unify `V32AS -p` with the packer; macOS check of the new scripts; Windows beta testing of `Make.bat`.

## Twelfth round (2026-11-22): v32frag, bootstrap 20261122, the test scripts on macOS

- **`bin/v32frag`** (`tools/v32frag.c`) scatters the files of a card or v32dev host disk image for demonstrating DEFRAG: plain or partitioned, word, byte or
  SPACESAVE volumes; nothing but the files' places changes; the written file is checked before it replaces the image (`IMAGE.bak` kept); only layouts
  DEFRAG's own algorithm (run on the host) can finish are kept, and its prediction matched DEFRAG's real moves exactly. `tests/frag.sh` (host),
  `tests/fragsim.sh` (DEFRAG in v32sim). v32mem: a compressed volume of more than 2^20 logical words is refused (it crashed).
- **Bootstrap `V32DOS-bootstrap-20261122`**: v32sim 20261122-dev. `tests/run.sh` takes 36 s (stock BIOS) and 49 s (V32BIOS) here, down from about 11 minutes.
  The v32sim install-layout request (docs/V32SIM-INSTALL-REQUEST.md) is in it.
- **Lookups**: `tools/simtools.sh` (v32sim's tools/) and `tools/findbios.sh` (the stock BIOS) for every test script, `tools/profile.py`, `tests/dev.py`;
  `tools/env.sh` no longer exports paths to a toolchain that is not there. `tests/vasdiff.sh` carries its macro input (`tests/vas/MACRO.ASM`).
  `.gitignore` ignored `tests/scripts/*.cmd` (the `*.cmd` rule): excepted now.
- Checked on the fresh 20261122 bootstrap: `tests/run.sh` 17/17 on plain and opt carts with the stock BIOS and V32BIOS (opt with V32BIOSOpt), `scripted.sh`
  2/2 on both BIOSes, `asmdiff` 39/39, `ccdiff` 9/9, `vasdiff` 8/8, `frag.sh`, `fragsim.sh`. macOS (user): `frag.sh`, `fragsim.sh` with V32BIOS, `run.sh` on both BIOSes and the opt cart.
- **DEFRAG on compressed volumes** (it refused them; the V32DFS volume inside SPACESAVE scatters like any other): a copy counts once SPACESAVE has stored it,
  and the units a file leaves, then the whole free space, are written with zeros, which gives back the room deleted files still took on the card (SPACESAVE's
  ratio rises). Kernel API: `volume_sync` returns stored/not, `unit_write`/`unit_read` report a full compressed volume or a silent host disk. DEFRAG's
  "1 block = N units" moved to the title bar (it ran into the legend). `tests/fragsim.sh` card 3; session10 goldens (that line only).
- Checked after the DEFRAG change: `tests/run.sh` 17/17 on plain and opt carts with the stock BIOS and V32BIOS, `scripted.sh` 2/2 both BIOSes, `asmdiff` 39/39,
  `ccdiff` 9/9, `vasdiff` 8/8, `frag.sh` 18/18, `fragsim.sh` 8/8 on both BIOSes.
- Still a DEFRAG limit: it can get stuck on layouts left by ordinary use, when no gap holds the next file (moving a file over its own old place is not safe
  against a cut without a journal); v32frag avoids such layouts.
- **For v32nix** (its note of 2026-11-22): SETUP's Save keeps settings it does not know (ranges 0–17 V32BIOS, 18–31 reserved for it, 32–55 v32nix /
  V32Firmware, in docs/BOOT.md; `bios/tests/settings.sh`); BOOTINFO word 1 = the boot device (word 0 `0x4E495807`, bit 2); the dangling
  PROPOSAL-V32NIX.md links replaced by a sentence.
- **Bootstrap `V32DOS-bootstrap-20261122b`**: v32cc 20261122-dev and v32sim 20261122-dev (second upload). Checked on it: `tests/run.sh` 17/17 on plain and opt
  carts with both BIOSes, `scripted.sh` 2/2 both BIOSes, `asmdiff` 39/39, `ccdiff` 9/9, `vasdiff` 8/8, `frag.sh` 18/18, `fragsim.sh` 8/8 both BIOSes,
  `bios/tests/trapvec.sh` 11/11, `bios/tests/settings.sh`. No golden changed.

## Thirteenth round (2026-11-23): v32sim's shared tools (its PROPOSAL-V32DOS.md, SD-1..SD-4 and the Question)
* **SD-1, SD-4** (status text): VS-1..VS-8 are done in v32sim since 20261025-dev (its `tests/run_batch_tests.sh`), `--symbols-all` is answered by v32as 20261101 (every `DATASYM+N` as `N,DATASYM+N,V`): both said so in this file already; the opening line of `V32SIM-PROPOSAL.md` and this file now agree.
* **SD-2** (thin wrappers): `tests/run.sh` calls v32sim's `tools/v32sim-golden.sh`, `tools/profile.py` splits with `v32sim-addrprof.py`, and `tests/mkcmd.py` is removed (`v32sim-session.py --prompt-symbol dos_print_prompt` writes byte-identical scripts for all 17 sessions: checked). `tests/session1..9.txt` (and their goldens) are `session01..09` now, as `tests/sessname.sh` expects (`sh tests/run.sh 4` found no file before).
* **SD-3** (bootstrap): `tools/bootstrap.sh` builds the bundled `src/v32sim` with its `tools/build-nogen.sh` and the stock-core tools with its `tools/oracle/build.sh` (`V32SIM_HOME` optionally names a live checkout instead); `tools/v32sim/build.sh` is removed, v32cxx (v32c++, its libc, its runners) is not in the bootstrap archive any more, v32sim is (`V32DOS-bootstrap-20261123`, 4.8 MB). V32DOS compiles its own sources with `v32cc --hosted` and used v32c++ for nothing else.
* **Question** (the `Host` helper of `tests/dev.py`): answered no: not generalized. `tests/dev.py` and `bios/tests/hostdisk.py` use v32sim's native v32dev host instead of `v32dev.py serve`.
