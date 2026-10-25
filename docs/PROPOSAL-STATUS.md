# Status of the proposals (updated 2026-10-25, second round; first checked against v32cc 20261025-dev and the v32as/v32ld of the same day)

V32DOS was rebuilt against both (cart, 28 modules, BIOS in C): all tests pass. Two small changes were needed in V32DOS, see "Effects".

## v32cc (`V32CC-PROPOSAL.md`): all eight answered
| # | status | checked how |
|---|---|---|
| VC-1 `#sound`/`#texture` ids | **done** (index per kind, in order) | two sounds + two textures: ids 0, 1 |
| VC-2 converted names in the xml | **done**; default xml now names `x.vtex`/`x.vsnd` *beside the xml*; `--rom-xml-ext` keeps the source directory | both forms written |
| VC-3 data relocations | **done in v32cc** (`--pic-data`; `v32as -r` gives `,C` / `,D`) but **blocked by a v32as bug**, see below | small program: correct; V32DOS module `byteaddr`: one word wrong |
| VC-4 undeclared callee | **done** (`implicit-function` warning with line; later `static` definition resolves) | |
| VC-5 `-E` | **done** | |
| VC-6 retiring `<v32libc.c>` | **API done** (`v32term_want/shown/dirty*/palette`, `v32term_changed`, `<v32term.h>`); V32DOS has **not yet switched** | header compared with v32cxx's |
| VC-7 compat switch | **done** (`--target-compat=v32cxx` = `--null 0`) | |
| VC-8 what survives | **done** (`--print-kept`, `-k 'PREFIX*'`) | |

## v32as / v32ld (`V32AS-PROPOSAL.md`)
| # | status |
|---|---|
| VA-1 data relocation kind | **done** (`datasym NAME`, third `-r` column `C`/`D`). **BUG**: with `v32cc --pic-data` output of a V32DOS module, the `call __function_main` word (image word 3) is reported `D`, not `C`. `v32mod` insists on code relocations at words 1 and 3 and stops ("unexpected start section"). Minimal repro: `docs/repro/v32as-reloc-kind-D.asm` (188 lines, reduced automatically from `mod/byteaddr.c`): `v32as -r x.rel -o x.vbin v32as-reloc-kind-D.asm` lists `3,0x...,D`. Small hand-written cases do not show it. |
| VA-2 `-C` with `--map` | **outstanding** (still refused) |
| VA-3 `v32ld` relocatable output | **outstanding** (README: "Not done") |
| VA-4 `--map` locations in diagnostics | **outstanding** (errors name only the .asm line) |
| VA-5 document the `-r` file (word index, sorted) | **outstanding**; the README documents the new column but not the index unit |

## v32sim (`V32SIM-PROPOSAL.md`)
No new v32sim was supplied: VS-1..VS-8 are all outstanding as far as I can tell.

## Effects on V32DOS
* `tools/mkrom.sh` and the Makefile/`Make.sh` pass `--rom-xml-ext` when the compiler has it (the new default xml no longer says where the source file is). Works with both the old and the new v32cc.
* `v32mod` keeps the compile-twice method until the v32as bug is fixed (the single-compile version is written and verified on the small case; the old one is `attic/v32mod-double-compile.c`).
* The bootstrap links `inc/` (v32cc's headers moved from `include/`).

## Update: second round (v32as fixes, same day)
`v32as` fixed the VA-1 bug (an uninitialised `datasym` field in a symbol, visible only when the heap reused freed blocks) and did VA-2
(`-C --map`), VA-3 (`v32ld -R`, partial link; `-r` already meant the relocation list), VA-4 (C-line notes after errors) and VA-5 (the
`-r` format is specified). `v32mod` now compiles each module **once** (`--pic-data`); its output (`mod/modfiles.h`, all 28 modules) is
byte-identical to the compile-twice version. **All v32cc and v32as requests are now closed**; only the v32sim ones (VS-1..VS-8) and
the optional use of v32cc's own libc remain. One open question from v32as: `--symbols-all` leaves out `__data_base+N` variables; V32DOS
would like them listed as kind `V` with the offset `N`.
