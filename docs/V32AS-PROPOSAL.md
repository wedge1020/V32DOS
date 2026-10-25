# Proposal to v32as / v32ld: what V32DOS would like, and why

> **Status 2026-10-25:** VA-1 was implemented (with a bug, `docs/repro/`); VA-2, VA-3, VA-4 and VA-5 are outstanding: see `PROPOSAL-STATUS.md`.

From: the V32DOS project. Against: the 2026-10-24 `v32as-project.zip` (README "Round-9 additions").

First, thanks: the round-9 work answered what the V32DOS port to `v32cc` ran into. In particular `--map` matching by base name (the
empty `.debug` problem: the map held `V32BIOS.asm`, the command line said `obj/V32BIOS.asm`), `--symbols`, `-MD` for Makefile
dependencies, the `datafile` search path, and the `-D!` override. I rebuilt V32DOS (cart, 28 modules, BIOS) and re-ran its regression session against this archive's `v32as`/`v32ld` and `v32sim`: it builds and passes
unchanged, and nothing from my earlier list of papercuts is open any more. What is left is smaller and concentrates on **relocatable images**, the one place V32DOS still has to do something
clever.

Summary (VA = v32as proposal):

| # | request | value | effort |
|---|---|---|---|
| VA-1 | A *data* relocation kind: `%datasym` and a third column in `-r` | V32DOS modules are compiled twice to find data relocations; this removes that | medium |
| VA-2 | `-C` together with `--map` | C file and line through the linker (`v32ld -g`) for separately compiled programs | small |
| VA-3 | `v32ld` relocatable output (partial link, `-r` objects) and `--emit-relocs` | build a loadable module from several `v32cc -c` objects | medium-large |
| VA-4 | Source locations of errors and warnings through `--map` | `asm line 5521` is useless when the text was generated; say `foo.c:123` | small |
| VA-5 | Pin down the `-r` file format in the docs | a loader depends on it | trivial |

---

## VA-1  A data relocation kind (with VC-3 in `V32CC-PROPOSAL.md`)

**What.** `-r FILE` lists `index,0xVALUE` for every word holding an address *resolved from a label*. A global variable emitted by
`v32cc` is not a label; it is `%define global_NAME <number>`. Checked on a minimal program (`int g; int f(int x){ g = x+1; return g; }`):
```
  6:  %define global_g 1
 13:  mov [global_g], R0
 14:  mov R0, [global_g]
-r:   1,0x20000010 / 24,0x20000003          <- the two code addresses; nothing for global_g
```
So the loader of a relocatable image cannot learn which words hold data addresses.

**Evidence.** V32DOS modules (`mod/*.c`, loaded at run time at an address the loader picks, with RAM at another) need both lists.
`tools/v32mod.c` gets the data list by assembling each module twice with different `--data-base` values and diffing. It works and has
caught a real bug (a word that differed by something other than the offset), but it doubles the assemble and compile work and depends
on how the compiler folds constants.

**Sketch.** A directive that declares a symbol whose uses are data relocations:
```
%datasym  __data_base            ; a symbol with value 0 in the image; uses are reported as data relocations
    mov  R0, [__data_base + 17]  ; label+integer already assembles; the kind is what is new
```
and `-r` gains an optional third column: `--relocs-kind` writes `index,0xVALUE,C` or `,D` (default output unchanged so nothing
breaks). `v32ld -r` the same. The compiler side is VC-3; either half is useful alone (hand-written asm could use `%datasym` today).

**If declined.** V32DOS keeps assembling twice. Nothing breaks.

## VA-2  `-C` with `--map`

**What.** `v32as -C -g --map a.asm.debug a.asm` is refused ("--object cannot be combined with ... -g, -r, --map ...") because the
linker decides addresses. Debug info is stored in the object, but only asm file and line. With `--map` the C file/line could be stored
the same way, and `v32ld -g` would then write the C overlay that `v32sim -L C` reads.

**Evidence.** Running the command above on a one-function program gives the refusal quoted; so a program built from `v32cc -c` objects and
`v32ld` cannot have C-level debugging. V32DOS builds everything as one translation unit, so it does not hurt yet, but separate
compilation (the on-system build of `v32nix`, any library) will.

**Sketch.** Accept `--map FILE` with `-C` (it is a pure per-instruction annotation, independent of addresses) and store the mapped
file/line in the object's debug records instead of the asm file/line.

**If declined.** C-level debugging only for one-file programs.

## VA-3  `v32ld` relocatable output

**What.** README: "Not done: relocatable (`-r` object) output." A partial link (`v32ld -r a.v32ob b.v32ob -o ab.v32ob`) that keeps
unresolved externs and the relocation table; and `--emit-relocs` that writes the final relocation list *with* the image (the existing
`-r FILE` does the list, but code only; see VA-1).

**Evidence.** Today V32DOS compiles a module as one source file (`mod/spacesave.c` includes its helper `ss_core.h`). Shared helpers could
be an archive (`-A` exists) linked into each module, which needs no partial link at all. The partial link only matters for "module =
several objects, loaded as one". Lower priority than VA-1.

**If declined.** One translation unit per module, as now.

## VA-4  Source locations in diagnostics via `--map`

**What.** When `--map` is given, an assembler error or warning such as `a.asm:5521: unknown label x` should also say `a.c:123`
(the nearest preceding mapped instruction; for a line with no mapping the previous mapped line plus "after"). Today the user has to
open the generated `.asm` and search backwards.

**Evidence.** Errors in generated code are almost always compiler or `-k` problems, and the asm file is thrown away with `make clean`.

**If declined.** Keep the `.asm`; read it.

## VA-5  Document the `-r` file

State in the README: `index` is a zero-based **word** index into the image (not a byte offset, not counting the VBIN header), `0xVALUE`
is the value *as assembled* (so a loader adds `new_base - assembled_base`), and the list is sorted by index. I inferred all three from
output; V32DOS's loader and `v32mod` rely on them.

---

## Not asking for

`-E`, `--symbols`, `-MD`, archives and `--entry` exist and are what V32DOS wants. `--standard` is used by nothing in V32DOS (the
enhanced syntax is what `v32cc` writes by default) but is a good safety net for anyone who feeds the output to the stock `assemble`.
