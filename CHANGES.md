# V32DOS changes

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
