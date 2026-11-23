# Proposal to v32sim: what V32DOS would like, and why

> **Status 2026-11-05 (still true 2026-11-23):** all eight requests are done in v32sim 20261025-dev and later (v32sim's `tests/run_batch_tests.sh`, 25/25); see `PROPOSAL-STATUS.md`. The text below is the original proposal.

From: the V32DOS project. Against: `v32sim 20261024-dev` (the archive of 2026-10-24).

V32DOS's regression test (`tests/run.sh`) drives a whole DOS session through `v32sim` headless: a v32kbd is attached, a command is
typed, the screen is dumped with `console`, repeat, and the dump is compared with a golden file. It passes unchanged with the new
`v32sim`. Debugging V32DOS and the BIOS uses `break`, `backtrace`, `-L C --source` with the `v32cc -g` + `v32as --map` files. The
asks below are what that automation and that debugging lacked. Measured against the same session: the command file is 3 lines per
wait, and ten grep patterns remove simulator noise from stdout.

| # | request | value | effort |
|---|---|---|---|
| VS-1 | Symbols (labels, C globals) wherever a number is accepted: `print`, `display`, `watch`, `x` | debugging C programs; `--dump` already resolves them | small-medium |
| VS-2 | `run N` / `wait N` (relative frames) | replaces `watch TIM_FrameCounter = F` + `continue` + `unwatch` | small |
| VS-3 | `until TEXT [timeout N]` on the text console | waiting for the DOS prompt instead of guessing frame counts | medium |
| VS-4 | A quiet batch mode: no prompt echo, no register banner, no instruction line | stdout becomes exactly what the script asked for | small |
| VS-5 | `expect` and exit codes | a test that fails says so; `make test` needs no golden-file diff for simple checks | small |
| VS-6 | `console FILE` / `screenshot` to a file, and `console` with attributes | no stdout scraping for the screen | small |
| VS-7 | Profile by C function (`--profile-top` aggregated over `-L C` debug info) | BIOS and DOS hot spots | small |
| VS-8 | Signed comparisons in `watch` | `watch [counter] < 0` | trivial |

---

## VS-1  Symbols in expressions

**What.** `help print` and `help watch` accept only registers, IO-port symbols and numeric addresses. A label or a v32cc global cannot be
named. Verified on a two-function C program loaded with `-L C --source`:
```
v32sim> break f            -> works  ([breakpoint] triggered on 0x20000003)
v32sim> backtrace          -> works  (#0 f  #1 main  #2 0x10000AD0)
v32sim> print g            -> [ERROR] syntax error near 'g' (column 7)
v32sim> print global_g     -> [ERROR] syntax error near 'global_g'
v32sim> watch g = 6 w      -> [ERROR] syntax error near 'g'
```
`break` and `--dump=1@counter` already look a label up "as given and then as `global_LABEL`"; the same lookup is wanted everywhere.

**Sketch.** In the lexer: an identifier that is a known label (or `global_` + identifier) is an address constant. Then
`print/d [g]`, `watch [g] == 6`, `display [buf+2] buf2`, `print &f`. `[name]` dereferences, as `[0x...]` does today. Arithmetic with one
`+`/`-` constant is enough (arrays, struct members at known offsets).

**Evidence.** Today the address of a global is looked up in the `.asm` file (`%define global_g 1`) and typed as a number.

**If declined.** Look it up by hand (what I do).

## VS-2  Relative waits

**What.** `run N` (or `wait N`): continue for N frames, then stop at the prompt. Today
```
watch TIM_FrameCounter = 600 fw
continue
unwatch fw
```
and the script has to track absolute frame numbers (`tests/mkcmd.py` keeps a running counter). In an earlier draft of that script I reused a frame
number and the run hung (the watchpoint is edge-triggered and the counter had already passed it), and `unwatch` without the label/index did nothing useful.
Both are my misuse of a documented behaviour, but a relative `run` cannot be misused that way.

**If declined.** `mkcmd.py` hides it.

## VS-3  `until TEXT`

**What.** `until "A:\>" timeout 600`: run until the text console (the same capture `console` prints) contains the string, or stop
after the timeout and say which happened (exit code 1 in batch mode). Matching on the last N rows is enough.

**Evidence.** `tests/session01.txt` gives every command a frame budget (default 120, `asm` needs 900, `basic` 600) and the test always waits
the full budget. A prompt-wait would make the test 3-5x faster and would not fail on a slow machine or a build that gets slower.

**If declined.** Keep fixed budgets, as now.

## VS-4  A quiet batch mode

**What.** `--batch` (or `-q`): no `v32sim>` prompt, no echo of commands, no `[AAAAAAAA] HH HH HH HH OPC` instruction line after each
stop, no final register banner (unless asked for with `regs`), `console` and `print` output on stdout, diagnostics on stderr.

**Evidence.** `tests/run.sh` filters with
```
grep -v '^\[[0-9A-F]\{8\}\]\|^v32sim>\|^IP:\|^IR:\|^IV:\|^\[wpoint\|^Watchpoint\|^Vircon32 Sim\|^=====\|^\[ OFFSET'
```
and a new kind of line in the output would break the test. The 2026-10-24 version added none that matter, but the filter is a liability.

## VS-5  `expect` and exit codes

**What.** `expect console "text"` (and `expect print R0 == 5`) that, in batch mode, ends the run with a non-zero exit code and a message
on the first failure. `quit N` sets the exit code. Today any failure shows up only in a diff.

**If declined.** Golden files (what V32DOS does).

## VS-6  Screen output to a file, with attributes

**What.** `console FILE` (write to a file, still print without arguments). Optionally `console --attrs` which writes the text colour per
character in a simple form (a second grid of hex digits), so a test can check "this word is red".

**Evidence.** V32DOS has a coloured prompt and error messages; a text dump hides whether the colour was right. Screenshot comparison can catch it but is brittle across emulator changes.

## VS-7  Profile by C function

**What.** `--profile-top=N` lists the hottest *addresses*. With `-L C` debug info loaded, add `--profile-by=function` (sum over the
addresses of each function; `v32as --map` puts the function in the label column).

**Evidence.** Per-address counts need a manual join with the map to say which C function is hot (the BIOS memory test and V32DOS's file commands are the obvious candidates; I have not profiled them yet).

## VS-8  Signed watch comparisons

**What.** `help watch`: "Comparisons are unsigned 32-bit". A signed variant (`<s`, `>s`, or a `/d` format as for `print`) for counters
and error codes that go negative. Trivial and optional.

---

## What already works well

`--v32kbd` + `kbd type`, `console` (80x24 and BIOS layouts), `--fast`, `--max-frames`, `-M` memory cards, `--dump`, `--fixed-clock`,
`--seed`, `--profile-out`, `-L C --source`, and the C-name `break`/`backtrace`. V32DOS's test masks the clock lines today; `--fixed-clock` could replace that masking.
