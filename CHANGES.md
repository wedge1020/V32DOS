# V32DOS changes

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
- **Partition type 4 = v32nix volume** (docs/PROPOSAL-V32NIX.md VN-1; docs/BOOT.md): `PART_NIX`; FDISK P/D offer `N` (a v32nix volume), T shows it;
  `v32mem partition card 64K,%32K,*`; the kernel's `partition` / `disk_partition` take `mode[i]` 3 (cleared, not formatted, no drive letter);
  V32DFS volumes overlapping one are not mounted. Test: `tests/session12.txt`; goldens of sessions 3 and 4 regenerated (one new help line).
- **v32nix patch, integration (v32dos-v32nix2)**: `tests/session13.txt` (a card with a v32nix volume alone: no `MEM:`), `tests/nixpart.sh` (`v32mem` `%SIZE`, no emulator),
  `bios/tests/trapvec.sh` (the fault vector, self-checking), the V32BIOS goldens (`tests/golden-v32bios/`: sessions 3, 4 changed, 12, 13 new); docs/BOOT.md (types 5 and up free,
  overlap rule for types 2..4, BOOTINFO word 0 wherever RAM is said to be zeroed, the trap cells and the stack), `bios/docs/BOOT.md`, `bios/README.md`, MODULES.md (`mode[i]` 3), COMMAND.md (FDISK `N`),
  BUILD.md; `CARD_PART_NIX` in `bios/inc/defines.h`; the stale "make asmapi" in `tools/mkasmapi.sh`. Open: the trap cells and a deep stack (docs/PROPOSAL-V32NIX.md VN-2).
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
