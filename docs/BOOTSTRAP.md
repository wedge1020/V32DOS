# Bootstrap: getting a fresh session (or machine) building V32DOS

The sandbox where V32DOS is developed is ephemeral: nothing survives a new chat except the attachments. So the toolchain is
rebuilt from sources every session, from ONE slim archive, `V32DOS-bootstrap-<date>.tar.gz` (about 5 MB), the same idea as
v32nix's bootstrap.

## Starting a session
Attach `V32DOS-bootstrap-<date>.tar.gz` and the latest `V32DOS-project-<date>.zip` then:

    unzip V32DOS-project-<date>.zip -d V32DOS && cd V32DOS
    # optional: V32SIM_HOME=/path/to/v32sim  (a live checkout instead of the archive's v32sim)
    make bootstrap BOOT=/path/to/V32DOS-bootstrap-<date>.tar.gz     # ~60 s, builds toolchain/
    . tools/env.sh                                                   # PATH, V32DOS_BIOS
    make full                                                        # cart + 28 modules + V32BIOS (~5 s)
    sh tests/run.sh                                                  # headless DOS session vs tests/golden (v32sim's tools/v32sim-golden.sh)

Needs: cc and g++ (C++17), make, python3, libpng-dev and libreadline-dev, (no v32sim checkout: it is in the archive). Not needed: flex/bison (generated sources are in the
archive), SDL2 (a Python `wav2vircon` stand-in is installed when it is missing).

## What is in the archive
| `src/` | from | used for |
|---|---|---|
| `v32cc` | v32cc-project.zip | the C compiler and its ISO libc (built by `tools/bootstrap.sh`) |
| `v32as` | v32as-project.zip + `gen/` | `v32as`, `v32ld`; `gen/` is flex/bison output so only cc is needed |
| `v32sim` | v32sim-project-*.zip (20261205-dev), with `gen/` committed upstream | `tests/run.sh`, `tests/dev.py`, `tools/profile.py`; `tools/` golden runner and session driver; builds the stock-core tools |
| `ComputerSoftware` | official Vircon32 sources (with the v32io patchset applied: v32io, v32dev, v32dev-server, bios-menu); no SimplifiedEmulator | `packrom`, `png2vircon`, `v32shot/peek/v32orun` (built by v32sim's `tools/oracle/build.sh`), StandardBios (a `COMPUTERSOFTWARE=DIR` checkout replaces it) |
| `v32opt` (optional) | assembly optimizer | `v32opt` for `make opt` / `make bios-opt` (`-O2` default; the default v32cc output is optimized, no `--standard` needed) |

**v32sim is in the archive** (`src/v32sim`: the source with its committed `gen/`; cut without `.git`, `obj`, `bin`, `dist`, `screenshots`, `bios`, `cart`), so the archive plus the V32DOS zip is all a session needs. It is the one place for running, testing, profiling and debugging: `tools/bootstrap.sh` builds it (`tools/build-nogen.sh`) and the stock-core tools (`tools/oracle/build.sh`: `packrom`, `wav2vircon`, `v32peek`, `v32shot`, the oracle runner `v32orun` and its `v32run`/`v32prof`/`refrun` wrappers, StandardBios), and links `toolchain/v32sim` to it; `tests/run.sh`, `tests/dev.py`, `tools/profile.py` and the other test scripts find `tools/v32sim-golden.sh`, `v32sim-session.py`, `v32sim-addrprof.py` through `tools/simtools.sh` (`toolchain/v32sim/tools`). `V32SIM_HOME=/path/to/v32sim` is an optional override: a live checkout is built and used instead of the bundled copy (and wins in `tools/simtools.sh`). **v32cxx is not in the archive**: V32DOS builds with `v32cc --hosted`, so v32c++, its libc and its runners are not needed (bootstraps up to `20261122b` carried it; `bootstrap.sh` ignores it).

`MANIFEST.txt` records the sha256 of each source zip. Current archive: `bootstrap/V32DOS-bootstrap-20261213.tar.gz` (5.5 MB; replaces 20261206): v32cc 20261213-dev (`f47f6ef8-v32cc-project-20261213.zip`: `--long-long=64` and `<v32tlsf.h>`/`--malloc`, both opt-in; no patch, VC-12 is upstream), v32as 20261207 (`765c88a2-v32as-project-20261207.zip`), v32sim 20261213-dev (`7c5cd5d4-v32sim-project-20261213.zip`: repeatable `--dump`, `-r` with `-C` waits), v32opt 20261208-dev (`0e46b781-v32opt-project-20261208.zip`: only its own `make check`; the optimizer is unchanged), and ComputerSoftware carried over. No grammar file changed (v32as `lexer.l`/`parser.y`, v32sim's four), so flex was not needed: v32as's `gen/` was reused and v32sim's is committed. ComputerSoftware: the v32io 20261207 patchset (keyboard layouts are firmware and emulator-input changes) still matches the archive's copy (`v32io`, `v32dev-server`, `biosmenu` reverse-apply cleanly; `v32dev`'s hunks are under `v32dev-server`'s), and V32DOS builds only `packrom`, `png2vircon`, the oracle tools and StandardBios from it, so it is carried over. Checked on this archive: `make bootstrap` (48 s), `make full`, `make opt`, `make bios-opt`, `tests/run.sh` 18/18 (plain and `bin/V32DOSOpt.v32`), `tests/run-rom.sh` 17/17.

Previous archive, 20261206: `bootstrap/V32DOS-bootstrap-20261206.tar.gz` (5.4 MB; replaces 20261125b): v32cc 20261205-dev (`97db7453-v32cc-project-20261205.zip`) **with one patch**, v32as 20261205-dev (`698af853-v32as-project-20261205.zip`; `lexer.l` changed, so `gen/` was regenerated with flex 2.6.4), v32sim 20261205-dev (`3107d8c6-v32sim-project-20261205.zip`; its `gen/` is committed), v32opt 20261205-dev (`ec48d627-v32opt-project-20261205.zip`), and ComputerSoftware carried over. The patch is `docs/V32CC-VC12.patch` (`MANIFEST.txt`: `v32cc  patched: ...  v32cc-VC12.patch`): v32cc, as uploaded, cannot compile v32as 20261205's `const struct srcnote *next` member (the const copy of a struct made inside its own body stays incomplete), so `make full` stopped at V32AS.COM; the request to the maintainer is `docs/V32CC-VC12.md`. `tools/make-bootstrap.sh` applies every `KEY*.patch` it finds beside the zips (`-p1`, from the project's root) after cutting that project, and records it in the manifest; leave the patch out of the input directory once v32cc has the fix. `mod/buildvas.sh` also has a fallback for a v32cc without it. **ComputerSoftware was not re-cut**: the `ComputerSoftware-main.zip` of 20261206 is the stock repository, without the v32io patchset the archive's copy has; its DevelopmentTools and VirconDefinitions are the same files, and the four patches of the v32io project (`emulator/v32io`, `v32dev`, `v32dev-server`, `biosmenu`, applied in that order with `patch -p0` from the repository's root) turn it into byte-identical copies of the archive's files (checked), so carrying the old cut over loses nothing. To re-cut from a fresh stock zip, apply those four patches to it first.

Previous archive (`V32DOS-bootstrap-20261125b.tar.gz`, 6.1 MB; replaces 20261125): v32cc 20261125-dev (`a048471f-v32cc-project.zip`: the stock-`compile` drop-in mode, the link's RAM check `-Wram-size`, `-Wint-conversion` (off by default), `#title`/`#version` kept in objects, every output in binary mode), v32opt 20261125-dev (`37ce7986-v32opt-project.zip`: documentation and translations only, the code is the same as `def40524`), ComputerSoftware (`24fa8224-ComputerSoftware.zip`: its first zip, so its MANIFEST line has a sha256 now; the sources in the cut are the same files as before, the v32io patchset already applied), v32as 20261125-release and v32sim 20261124-dev carried over (the new uploads `b80fe2e4-v32as-project.zip` and `1f093e6d-v32sim-project-20261124.zip` have the same sha256 as the zips they came from, so no flex was needed). A project carried over from an older archive keeps its MANIFEST line (name, sha256 and zip name) with a "carried over from ..." note, so the sha256 of the original zip survives any number of re-cuts; ComputerSoftware had no zip hash until 20261125b. Deliberately left out: binaries, the GUI emulator, ComputerSoftware's `SimplifiedEmulator` and `ExtendedDevTools` (stubs of v32cxx, v32lua, v32opt), v32io, v32nix, demos.

## Re-cutting it
When an upstream project changes, put the new zips in a directory and run

    tools/make-bootstrap.sh --from V32DOS-bootstrap-OLD.tar.gz DIR [NEW.tar.gz]

Projects missing from DIR are carried over from `--from` (a v32nix bootstrap works too: same `src/<name>/` layout). Cutting
`v32as`/`v32sim` from a zip needs flex and bison once, to produce `gen/` (in this sandbox flex was built from source into
`/opt/flex`; `tools/env.sh` adds it to PATH when present). With the flex-2.6.4 tarball:
`tar xzf flex-2.6.4.tar.gz && cd flex-2.6.4 && ./configure --prefix=$HOME/flex && make && make install`, then put `$HOME/flex/bin` on PATH (needs `m4`).
`tools/make-bootstrap.sh` hashes with `sha256sum` or, where that is missing (macOS), `shasum -a 256`; it uses only POSIX `sh`, `tar`, `grep`, `sed`, `awk` and `mktemp -d`.
`tools/make-bootstrap.sh` reuses a project's `gen/` when its grammar files are unchanged, so flex is only needed when a `.l`/`.y` changed (v32sim's did in 20261109, v32as's `lexer.l` in 20261121, and v32as's `lexer.l` and `parser.y` again in 20261125-release, so its gen/ was regenerated with flex 2.6.4).

## Toolchain layout (toolchain/)
`bin/` holds the tools; `inc` (or `include`, in older v32cc) and `lib` are symlinks into `src/v32cc` (v32cc finds its headers and libc next to itself).
Since v32cc 20261025 (VC-10) it canonicalises include paths, so `bin/v32cc` can be a plain copy; before that, a copy beside the symlinked `inc/` made `--hosted`
report "duplicate definition" of every stock header function. V32DOS uses v32cc's own libc (`--hosted`); there is no `toolchain/libc` any more (it was v32cxx's).

## Known sandbox limits
`wav2vircon` here is the Python stand-in; the real one needs SDL2. `Make.bat` (Windows) is untested.

**Update (v32cc 20261206-dev).** The v32cc zip of 2026-12-06 contains the VC-12 fix (`complete_qualified` in `src/type.c` and `src/parse_decl.c`), so `docs/V32CC-VC12.patch` is no longer needed: leave it out of the input directory of `tools/make-bootstrap.sh`, and the manifest then has no "patched" line for v32cc. The fallback in `mod/buildvas.sh` is harmless and can be removed.
