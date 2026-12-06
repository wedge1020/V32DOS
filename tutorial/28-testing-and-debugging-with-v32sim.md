# 28. Testing and debugging with v32sim

**Readers:** maintainers and advanced users. V32DOS is tested without a console and without a person: a simulator, `v32sim`, runs the cartridge, **types** at it through a simulated keyboard, and compares what the screen shows with a file of what it should show. The same simulator is the debugger: breakpoints by C function, backtraces, an instruction profile. This chapter is both.

Everything here was run on the tree of this tutorial. Run `. tools/env.sh` first ([chapter 27](27-building-and-changing-v32dos.md)).

## Contents

- [The idea: sessions and golden screens](#the-idea-sessions-and-golden-screens)
- [Running the tests](#running-the-tests)
- [Writing a session](#writing-a-session)
- [When a test fails](#when-a-test-fails)
- [The other suites](#the-other-suites)
- [Debugging: break, look, finish](#debugging-break-look-finish)
- [Profiling: where the time goes](#profiling-where-the-time-goes)
- [Capturing a screen for a document](#capturing-a-screen-for-a-document)
- [Try it](#try-it)

## The idea: sessions and golden screens

A **session** is a text file of what to type, one command per line. The test runner:

1. makes a blank memory card and copies the files of `tests/files/` onto it;
2. starts the cartridge in `v32sim` with the card and a **simulated `v32kbd`** on the keyboard port;
3. types the session: each line, then waits for the **prompt** to come back (not for a number of frames, so a slower build still passes), then dumps the screen as text;
4. compares those dumps with the **golden** file of the session, `tests/golden/sessionNN.txt`.

The screens in this tutorial were produced the same way. The tests and the documentation share one mechanism, which is why the examples can be trusted: if a screen here is wrong, a test would have said so.

Only what *varies for no good reason* is masked, by `tests/mask.sed`: sizes and free-space figures, the clock, memory figures, the version line. Nothing else is.

## Running the tests

```text
sh tests/run.sh                  # every session, against the stock BIOS
sh tests/run.sh 4 8              # only sessions 4 and 8
sh tests/run.sh bin/V32DOS.v32 bin/V32BIOS.v32    # with V32BIOS
sh tests/run.sh -u 15            # write the golden file of session 15 (see below)
```

There are 18 sessions, taking about a minute for all of them. Each prints one line:

```text
pass session16
pass session17
pass session18
```

or `FAIL sessionNN` and a diff. With `V32BIOS.v32` as the second argument the same sessions run under the BIOS, and compare with `tests/golden-v32bios/`; `sh tests/run-rom.sh` runs them with the kernel *inside* V32BIOS running (its own golden files, `tests/golden-rom/`, and every session but 04, which does not fit that card).

## Writing a session

A session file is the same syntax as the one the screens of the tutorial came from. The top of one of the real ones, `tests/session04.txt`, which tests byte-addressed and compressed volumes:

```text
mem:
{Which (ENTER}fdisk
{(0-8, ENTER to cancel)?}~p
{MEM: ?}~3
{MEM2: ?}
{MEM3: ?}
{Proceed (Y/N)?}
{Which (ENTER}~y
=Card prepared: 3 volume(s)
```

The rules:

| line | means |
|---|---|
| `command` | type it and Enter, then wait for the prompt, then dump the screen |
| `{TEXT}command` | type it, then wait until the screen shows `TEXT` instead of a prompt: for a program that asks something |
| `{TEXT}~keys` | the same, but type the keys **without** Enter: for a program that reads single keys |
| `N:{TEXT}...` | wait at most `N` frames (default 600) |
| `=TEXT` | **check** that the screen shows `TEXT` now; the run fails if not |
| (empty) | just Enter |
| `@hold KEY N` | hold a key for `N` frames, then dump the screen |
| `@run N` | run `N` frames with no input |
| `@console` | dump the screen now |
| `#...` | a comment |

A full-screen program that never returns to the prompt, such as `FDISK`, is driven with `{TEXT}` waits, as above. A plain line after one would wait for a prompt that does not come.

What a dump looks like is what a person would see: the text of the 80 by 24 screen, trailing blanks and empty rows dropped. The golden file is those dumps, one after another.

## When a test fails

A failure shows the **difference** between the golden and what the screen now says. This is a real one, from this chapter's own work. A change to the C library headers made the compiler's output for a sample program larger:

```text
@@ -119,7 +119,7 @@
 0
 MEM:\>
 MEM:\>cc libtest.c
-N words, 427 code and 23 data relocations -> _CCTMP.COM
+N words, 435 code and 40 data relocations -> _CCTMP.COM
 LIBTEST.COM written
FAIL session15
```

Read it like this. `-` is the golden, `+` is what the screen said now. The `N` is the masked size. The numbers that differ are the counts of relocations in the program: **expected**, since the change was to the header that program includes. The test did its job: it noticed. The way to say "yes, that is the new right answer" is to write the golden again, **for that session only**:

```text
sh tests/run.sh -u 15                              # the stock BIOS's golden
sh tests/run.sh -u 15 bin/V32DOS.v32 bin/V32BIOS.v32   # the BIOS's
sh tests/run-rom.sh -u 15                          # the in-ROM kernel's
```

Check that the diff of the golden is **exactly** what you meant, and no more. A golden file is a statement, and updating one without reading the change is how a test stops meaning anything.

If the difference is *not* what you expected, the runner says so: replay the session with `sh tests/diag.sh N` (backtrace, locals, counters).

> [!NOTE]
> **Maintainers:** a failing session that says only "timeout" means the prompt did not come back: a hang, or a program that asks a question the session did not answer. Run it with `{TEXT}` waits and `@console` to see where it stands.

## The other suites

| script | tests |
|---|---|
| `tests/scripted.sh` | sessions written as `v32sim` commands (`tests/scripts/NAME.cmd`) for what typed sessions cannot do: single keys in a full-screen program, and the **colours** of the screen |
| `tests/asmdiff.sh` | `ASM.COM` against the host assembler: the same module, byte for byte, for every module in the tree |
| `tests/ccdiff.sh` | `CC.COM` against the host compiler |
| `tests/frag.sh`, `tests/nixpart.sh` | the host tools on card images, with no emulator |
| `tests/dev.py` | host disks ([chapter 15](15-ram-disks-and-host-disks.md)) |
| `bios/tests/*.sh` | V32BIOS: the fault vector, the settings, screens |

Each prints a status line within 80 columns and exits with 0 only if everything passed, so they chain: `sh tests/run.sh && sh tests/scripted.sh && sh tests/run-rom.sh`.

## Debugging: break, look, finish

`v32sim` is a debugger. Give it the cartridge's **debug files**, which the build writes in `obj/`, and it knows C function names and source lines. Here is a real session on V32DOS: stop when the file system opens a file, and ask how we got there.

The commands (this is the file `dbg.cmd`):

```text
run 300
break dos_fopen
kbd type "type hello.bas\n"
continue
backtrace
finish
```

and the invocation:

```text
v32sim -q --batch -x --max-frames=3000 --v32kbd=2 \
    -B toolchain/bin/StandardBios.v32 --fast -M card.memc \
    --symbol-file=obj/V32DOS.asm.sym --cart-c-debug=obj/V32DOS.vbin.debug \
    --fixed-clock bin/V32DOS.v32 < dbg.cmd
```

The commands run 300 frames (the boot), set a breakpoint on the C function `dos_fopen`, type `type hello.bas` and Enter on the simulated keyboard, and continue. The simulator stops:

```text
[breakpoint] triggered on 0x20003C53 (fs.c:1894 in dos_fopen)
#0  dos_fopen (fs.c:1894)
#1  mod_is_module (loader.c:727)  [0x20007496]
#2  sh_exec_file (shell.c:1277)  [0x20009515]
#3  sh_execute_simple (shell.c:1417)  [0x20009848]
#4  sh_redirected (shell.c:563)  [0x200083D2]
#5  execute_line (shell.c:1439)  [0x20007952]
#6  sh_typed (shell.c:1448)  [0x2000987D]
#7  main (V32DOS.c:439)  [0x2000AAFB]
```

That is [chapter 24](24-how-v32dos-works.md) as a stack: `main` hands the typed line to `sh_typed`, which splits redirections (`sh_redirected`), which runs the simple command, which executes the file, whose first act is to ask whether it is a **module**: `mod_is_module` opens the file to read its magic. The first `fopen` for `TYPE` is not the one for `hello.bas` at all; it is the shell looking at `TYPE.COM`. (`finish` then runs until `dos_fopen` returns, back to `loader.c:727`.)

The commands you will use most:

| command | does |
|---|---|
| `break NAME` / `break FILE:LINE` | stop at a C function or source line (`tbreak`: once) |
| `continue`, `run N` | go on; run N frames |
| `step`, `next`, `finish` | one line (into, over); run until the function returns |
| `backtrace`, `frame`, `up`, `down` | the call stack, and moving along it |
| `print X`, `x ADDR COUNT`, `locals` | look at a register, a C global, memory, local variables |
| `watch LOC OP VAL` | stop when a register or a memory word changes as given |
| `kbd type "..."` | type on the simulated keyboard |
| `console` | dump the text screen |
| `screenshot FILE` | write a PNG of the screen |
| `save FILE`, `restore FILE` | the whole machine state |
| `help` | the full list |

> [!NOTE]
> **Programmers:** give it the **cartridge's** debug file (`--cart-c-debug`) so that names are the C names. A name the simulator does not know (`break: no label named ...`) usually means the debug files are missing or from a different build.

## Profiling: where the time goes

The console runs 15,000,000 instructions a second, one cycle each, so a frame is 250,000 instructions. Time is instructions, and `v32sim` counts them exactly. Add `--profile-by=function --profile-top=8` to the same run, with a script that types `type hello.bas` and waits 200 frames:

```text
# 5207181 instructions executed; hottest functions:
     1403438  27.0%   2060 addresses  main  (from 0x2000AA8B)
      935693  18.0%    748 addresses  (no label, RAM)  (from 0x00120167)
      888441  17.1%     20 addresses  slen  (from 0x200005A9)
      453131   8.7%     94 addresses  bya_read_dir  (from 0x200052B2)
      224870   4.3%    185 addresses  cart_decode  (from 0x20002A93)
      141792   2.7%     64 addresses  dfs_clear  (from 0x20001D9A)
      126064   2.4%     92 addresses  mod_rdblock  (from 0x2000A35A)
      114780   2.2%     10 addresses  draw_region_zoomed_at  (from 0x20000417)
```

The run was 500 frames: the boot, one command, and the waiting between, 5.2 million instructions or about 21 frames' worth of work. `main` is the largest share (the compiler folded smaller functions into it, and the loop that waits for a key is in it); `slen`, the string length, comes next at 17%; `bya_read_dir` is a byte-addressed volume's directory being read; `cart_decode` unpacks a module from the cartridge; and a line with **no label** in RAM is code that was loaded, here `TYPE.COM` itself. (`tools/v32sim-addrprof.py` and `python3 tools/profile.py basic|asm` name addresses in modules too.)

Profile **before** optimising: the hot function is rarely the one you guessed.

For a program with frames of its own, `--frame-stats=FILE` writes the load of every frame (CPU and GPU percent, draws), and `tools/v32sim-statdiff.py BEFORE AFTER` compares two runs.

## Capturing a screen for a document

The screens of this tutorial were made by `cap2.sh`-style scripts, which are only the session mechanism with the screen dump kept. The mechanism for any screen:

```text
v32sim ... --console             # print the text screen when the run ends
console FILE                     # in a script: write it to a file
screenshot --plain FILE.png      # the picture
```

and for the BIOS's own graphics screens (POST, SETUP), `v32shot BIOS.v32 CART.v32 SCRIPT out_prefix FRAME...` with a script of gamepad events writes the screen at the frames you name (chapter 26's pictures).

## Try it

1. **Maintainers.** Run `sh tests/run.sh` and read the output. How long does it take? Which session is the slowest?
2. **Maintainers.** Write a session of your own, `tests/session19.txt`, that makes a RAM disk, copies a file into it, and checks it with `=TEXT`. Write its golden with `-u 19`.
3. **Maintainers.** Break something: change a message in `src/cmds.c`, rebuild, run the tests. Which sessions fail, and what does the diff show?
4. **Programmers.** Repeat the debugging session of this chapter with `break dos_print_prompt`. What is the backtrace? Why is it so short?
5. **Programmers.** Use `finish` and `locals` in `dos_fopen`. What is the name it was called with the second time?
6. **Students.** Profile the boot with no typing. What are the three hottest functions? Which of them could the system avoid calling?
7. **Advanced.** Compare the profile of `CC` compiling `LINES.C` with the figures `CC -v` printed in chapter 22 (76 frames for the compile).

---

← [27. Building and changing V32DOS](27-building-and-changing-v32dos.md) · [Index](README.md) · [Quick reference](quick-reference.md) →
