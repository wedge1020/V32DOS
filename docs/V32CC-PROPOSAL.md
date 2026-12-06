# Proposal to v32cc: what V32DOS would like, and why

> **Status 2026-10-25:** All eight requests were answered in v32cc 20261025-dev: see `PROPOSAL-STATUS.md`.

From: the V32DOS project (an MS-DOS-like operating system for Vircon32: one cartridge, 28 loadable modules, and the V32BIOS).
Against: `v32cc 20261024-dev` with `v32as`/`v32ld` from the 2026-10-24 archive.

V32DOS switched from the stock `compile`/`assemble` and `v32c++` to `v32cc` + `v32as` on 2026-10-24. The cartridge, the 28 modules
and the BIOS C code all build, with identical behaviour (a scripted DOS session and 21 BIOS screens compare equal to the old
build). So these are not blockers; they are the places where the switch cost work, or still forces a workaround. Each is
self-contained: *what*, *evidence*, *sketch*, *if declined*. Effort is my guess from outside the code base.

Summary (VC = v32cc proposal):

| # | request | value | effort |
|---|---|---|---|
| VC-1 | `#sound` / `#texture` NAME defines the resource id | removes a per-program `#ifdef __V32CC__` shim; makes v32c++-style sources build unchanged | small |
| VC-2 | `--rom-xml` can name the *converted* resources | lets a Makefile do `png -> .vtex`, `wav -> .vsnd` with ordinary rules; drops `tools/mkrom.sh` | small |
| VC-3 | Relocation information for position-independent images (data addresses) | V32DOS modules are compiled **twice** to find data relocations; one compile would do | medium |
| VC-4 | Diagnose a call to a function declared later (or never) as a compile error at the call site | today a missing prototype on a `static` function surfaces as a link-time "undefined reference" | small |
| VC-5 | `-E` (preprocess only) | debugging `#include` chains and macros | small |
| VC-6 | Expose the terminal/console pieces needed to retire `<v32libc.c>` | V32DOS (and v32nix) compile v32cxx's libc *as source*; v32cc's own libc cannot yet replace it | medium |
| VC-7 | A stock-compatibility switch for the `(T *) 0` / NULL conventions | `--null 0` is needed everywhere; a single `--v32cxx-compat` bundle would be less error-prone | small |
| VC-8 | A documented way to ask "which symbols survive" | `-k` is invisible: a missing symbol is only found when a tool fails | small |

---

## VC-1  `#sound NAME "file"` / `#texture NAME "file"` define NAME as the resource id

**What.** In v32c++ source (and in the stock compiler) `#texture BiosTexture "assets/BiosTexture.png"` makes `BiosTexture` usable
as an integer id (0, 1, ... in declaration order, per kind). v32cc parses the line (it lists the file in the ROM xml) but does not
define the name.

**Evidence.** `V32DOS.c` has `#sound SND_TONE "assets/tone.wav"` and `select_sound (SND_TONE)`. With v32cc: `SND_TONE` undeclared.
I added
```
#ifdef __V32CC__
#define SND_TONE 0
#endif
```
which is correct only while it is the first sound; add a second `#sound` and the numbers silently drift from what `packrom` assigns.
The BIOS has the same pair (`BiosTexture`, `BiosSound`).

**Sketch.** In `preprocess.c`, where the `#texture`/`#sound` line is consumed, also define an object-like macro (or an `enum`
constant) NAME = running index for that kind. Textures and sounds are numbered separately, in order of appearance, as `packrom`
numbers them. Re-declaring the same file twice should keep one id.

**If declined.** Keep the `#define` shim; add a build check that its number matches the xml order.

## VC-2  `--rom-xml` should be able to name converted resources

**What.** `--rom-xml out.xml` writes `<texture path="assets/x.png"/>` and `<sound path="assets/x.wav"/>`. `packrom` wants the
*converted* files (`.vtex`, `.vsnd`). Every project therefore has to rewrite the xml after the compile.

**Evidence.** V32DOS `tools/mkrom.sh` (about 25 lines of shell) reads the xml, runs `png2vircon`/`wav2vircon` into the xml's
directory, writes `*.pack.xml` with the new names and then calls `packrom`. The BIOS makefile does the same by hand.

**Sketch.** Option A: `--rom-xml-ext` (default off) writing `x.vtex`/`x.vsnd` next to the source file name with only the extension
changed, so a Makefile pattern rule (`%.vtex: %.png`) does the conversion and `v32cc` stays out of the conversion business. Option B
(bigger, not needed): `--convert` running the converters itself. A is enough.

**If declined.** `tools/mkrom.sh` stays.

## VC-3  Relocation information for position-independent images

**What.** V32DOS loadable modules (`mod/*.c`) run at an address chosen at load time. Code addresses are covered by `v32as -r`
(label references). **Data addresses are not**: v32cc turns a global into `%define global_NAME <number>`, and the assembler cannot
tell that `mov R0, 17` means "address of a global" and not "the number 17".

**Evidence / current workaround.** `tools/v32mod.c` compiles every module **twice**, with `--data-base 0` and `--data-base 16`, and
treats every word that differs by exactly 16 as a data relocation (any other difference is an error, which has caught real bugs, so
the method is sound but indirect). It costs a second compile+assemble per module and relies on the compiler never folding a global's
address into a larger constant (`&g[3]`, `g + 1` fold; the difference stays exactly 16, so it works, but I do not like depending on that).

**Sketch.** Make the data base a symbol, not a number: with `--pic-data` (name of your choosing) v32cc writes
```
%datasym  __data_base           ; assembler learns: references to this symbol are data relocations
...
mov R0, __data_base + 17        ; was: mov R0, 17  (global_x)
```
and `v32as -r` adds a third column (`index,value,C|D`) for code vs data. `v32as` already accepts `label + integer`, so the encoding
side exists; what is new is the symbol *kind* and the column. (`%define global_NAME` can stay for `--symbols-all`/debugger use.)
This also lets `v32ld` produce a relocatable image from `-c` objects without the double compile.

**If declined.** The double-compile keeps working. It is the single most "clever" piece of V32DOS's build and I would like to retire it.

## VC-4  Early diagnosis of an undeclared callee

**What.** A `static` function used before its definition, with no prototype, compiled without a diagnostic and failed later at link
time with `undefined reference to '__function_ss_pread'`, naming no source line. Stock `compile` accepted it (C89 implicit
declaration). ISO C99 forbids it, so an error is defensible, but it should be an error *at the call*.

**Evidence.** `mod/spacesave.c`; the fix was four prototypes. Finding which call was responsible took a grep.

**Sketch.** Report `file:line: implicit declaration of function 'X'` when the call is parsed (a warning kind `implicit-function`
that `--warn-error` can promote, on by default); keep resolving it later if the function appears in the same unit, as stock does.

**If declined.** A line number in the link error (the object has the references' lines already, since `-g` knows them).

## VC-5  `-E`

**What.** Preprocess only, to stdout or `-o`. `v32as -E` and `-P` exist; `v32cc` has neither.

**Evidence.** V32DOS is one translation unit pulling in `<v32libc.c>` and `src/*.c`; macro and include problems are debugged by
reading the expansion, and only the compiler's own preprocessor gives the true one.

**If declined.** Work from the `-g` output and guesses.

## VC-6  Retiring `<v32libc.c>`

**What.** V32DOS needs: an 80x24 text terminal (`v32term`) that scrolls, has a palette and a dirty-line redraw; `printf` on it; `malloc`; and
the OSK. All of it comes from v32cxx's `libc/v32libc.c`, compiled as source into the cartridge. v32cc's own hosted libc cannot replace
it because the terminal internals are not exposed: `palette`, `want`, `shown` and `dirty` are private to the terminal implementation, and
the terminal code that V32DOS builds on reads and writes them directly.

**Sketch.** Either (a) ship the terminal as a documented header (`<v32/term.h>`: `term_put`, `term_set_color`, `term_palette`, `term_flush`
and a way to ask "which cells changed") in v32cc's libc; or (b) move the v32cxx libc into v32cc's tree as an optional `libc-v32term.v32a`
that both projects share. (b) is less work and ends the duplicate; v32cxx would then depend on v32cc for its library.

**If declined.** V32DOS keeps compiling v32cxx's libc as source (works).

## VC-7  One switch for "behave like v32c++/V32DOS"

**What.** Everything V32DOS compiles needs `--null 0`; (until its port to C on 2026-10-25) the BIOS also needed a matching `v32c++ --no-signed-shift` or a double shift lowering
happens. Both are conventions of the *source's* origin. A single `--target-compat=v32cxx` (null 0, data base, whatever else is
needed) would make "wrong flags" a one-line fix instead of a debugging session.

**Evidence.** The first v32cc cartridge build halted at IP 0x20, calling through a null function-pointer slot that was non-null
because `NULL == -1` (zero-filled tables are *not* null under the default). It took a session in the simulator to see it.

**If declined.** A prominent line in the README under "using v32cc with v32c++ or hand-written NULL == 0 code".

## VC-8  What survives dead-code elimination

**What.** Unreferenced globals and functions are dropped. Good. But a tool that finds a symbol *by name* in the asm (`v32mod` looks
for `global___v32mod_end`) finds nothing, and the failure is silent until the tool runs. I use `-k NAME`.

**Sketch.** `--print-kept` (or an entry in the `-g` debug file) listing the surviving globals and functions with their addresses,
and `-k` accepting a `prefix*` pattern. (`__attribute__((used))` already exists; mention it next to `-k` in `--help`.)

**If declined.** Nothing breaks; this is a convenience.

---

## What already works well (so you know what not to touch)

`--null`, `--data-base`, `-k`, `-g` plus `v32as --map`, `--rom-xml`, `--yield-points`, `-c` objects, `--hosted`/`--freestanding`:
all used by V32DOS. The 135-program v32cxx suite compiles and assembles with v32cc/v32as; the differences found were NULL and the
double shift lowering (see `docs/V32CC.md`). 'Fast' matters too: cartridge plus 28 modules in about 1.5 s.

Update 2026-10-25: V32BIOS (about 4,000 lines, `-b` mode, an `asm` block that `#include`s a 1.2 MB generated data file) was ported
from C++ to plain C and compiles with v32cc without a single warning; the result is about 1,300 words smaller than the v32c++ route and
its screens are pixel-identical. Nothing in the port needed a v32cc change.

---

## VC-12  A `const` copy of a struct made inside its own body stays incomplete

**What.** `typedef struct S { ...; const struct S *next; } S;` then `p->next->field` is "member access on incomplete type const struct S". v32as 20261205's
`srcnote_t` is this, so V32AS.COM and CC.COM could not be built. Details, the cause (`qualify()` copies the type before it is complete) and the patch:
[V32CC-VC12.md](V32CC-VC12.md), [V32CC-VC12.patch](V32CC-VC12.patch).

**If declined.** V32DOS drops the `const` from that one member in a copy of v32as's header at build time (`mod/buildvas.sh`).
