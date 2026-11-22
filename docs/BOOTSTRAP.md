# Bootstrap: getting a fresh session (or machine) building V32DOS

The sandbox where V32DOS is developed is ephemeral: nothing survives a new chat except the attachments. So the toolchain is
rebuilt from sources every session, from ONE slim archive, `V32DOS-bootstrap-<date>.tar.gz` (about 6 MB), the same idea as
v32nix's bootstrap.

## Starting a session
Attach `V32DOS-bootstrap-<date>.tar.gz` and the latest `V32DOS-project.zip`, then:

    unzip V32DOS-project.zip && cd V32DOS-project
    make bootstrap BOOT=/path/to/V32DOS-bootstrap-<date>.tar.gz     # ~80 s, builds toolchain/
    . tools/env.sh                                                   # PATH, V32DOS_BIOS
    make full                                                        # cart + 28 modules + V32BIOS (~5 s)
    sh tests/run.sh                                                  # headless DOS session vs tests/golden (v32sim's tools/v32sim-golden.sh)

Needs: cc and g++ (C++17), make, python3, libpng-dev and libreadline-dev. Not needed: flex/bison (generated sources are in the
archive), SDL2 (a Python `wav2vircon` stand-in is installed when it is missing).

## What is in the archive
| `src/` | from | used for |
|---|---|---|
| `v32cc` | v32cc-project.zip | the C compiler and its ISO libc (built by `tools/bootstrap.sh`) |
| `v32as` | v32as-project.zip + `gen/` | `v32as`, `v32ld`; `gen/` is flex/bison output so only cc is needed |
| `v32cxx` | v32cxx-project.zip, no demos/translations | carried along only (its `libc/` and v32c++ transpiler are no longer used by V32DOS: it builds with `v32cc --hosted`; the runners it used to carry are v32sim's) |
| `ComputerSoftware` | official Vircon32 sources (with the v32io patchset applied: v32io, v32dev, v32dev-server, bios-menu); no SimplifiedEmulator | `packrom`, `png2vircon`, `v32shot/peek` (built by v32sim's `tools/oracle/build.sh`), StandardBios |
| `v32opt` (optional) | assembly optimizer | `v32opt` for `make opt` / `make bios-opt` (`-O2` default; the default v32cc output is optimized, no `--standard` needed) |
| `v32sim` | v32sim + `gen/` | the one place for running, testing, profiling and debugging: built with its `tools/build-nogen.sh`; `tests/run.sh` and `tools/profile.py` use its `tools/` (`V32SIM_HOME`, set by `tools/env.sh`; an installed v32sim's are found too: `tools/simtools.sh`) |

`MANIFEST.txt` records the sha256 of each source zip. Current archive: `bootstrap/V32DOS-bootstrap-20261122b.tar.gz` (v32cc 20261122-dev: VH-1/2/5 for v32nix, `exit` ends a process under a kernel; v32sim 20261122-dev from `v32sim-project-20261122.zip`, the second upload of that day: much faster, and its `make install`/`sysinstall` put the tools in `~/.local/lib/v32sim/tools` / `PREFIX/Vircon32/v32tools/v32sim/tools`; v32as 2026-11-21 from the 20261121 cut, v32opt from `ae218abf-v32opt-project.zip`, v32cxx 20261109, ComputerSoftware carried over). A project carried over from an older archive keeps its MANIFEST line (name, sha256 and zip name) with a "carried over from ..." note, so the sha256 of the original zip survives any number of re-cuts; ComputerSoftware never had a zip hash, so its line has none. Deliberately left out: binaries, the GUI emulator, v32io, v32nix, demos.

## Re-cutting it
When an upstream project changes, put the new zips in a directory and run

    tools/make-bootstrap.sh --from V32DOS-bootstrap-OLD.tar.gz DIR [NEW.tar.gz]

Projects missing from DIR are carried over from `--from` (a v32nix bootstrap works too: same `src/<name>/` layout). Cutting
`v32as`/`v32sim` from a zip needs flex and bison once, to produce `gen/` (in this sandbox flex was built from source into
`/opt/flex`; `tools/env.sh` adds it to PATH when present). With the flex-2.6.4 tarball:
`tar xzf flex-2.6.4.tar.gz && cd flex-2.6.4 && ./configure --prefix=$HOME/flex && make && make install`, then put `$HOME/flex/bin` on PATH (needs `m4`).
`tools/make-bootstrap.sh` hashes with `sha256sum` or, where that is missing (macOS), `shasum -a 256`; it uses only POSIX `sh`, `tar`, `grep`, `sed`, `awk` and `mktemp -d`.
`tools/make-bootstrap.sh` reuses a project's `gen/` when its grammar files are unchanged, so flex is only needed when a `.l`/`.y` changed (v32sim's did in 20261109, v32as's `lexer.l` in 20261121, so its gen/ was regenerated with flex 2.6.4).

## Toolchain layout (toolchain/)
`bin/` holds the tools; `inc` (or `include`, in older v32cc) and `lib` are symlinks into `src/v32cc` (v32cc finds its headers and libc next to itself).
Since v32cc 20261025 (VC-10) it canonicalises include paths, so `bin/v32cc` can be a plain copy; before that, a copy beside the symlinked `inc/` made `--hosted`
report "duplicate definition" of every stock header function. `libc` is `src/v32cxx/libc`, kept for the transpiler only; V32DOS uses v32cc's own libc (`--hosted`).

## Known sandbox limits
`wav2vircon` here is the Python stand-in; the real one needs SDL2. `Make.bat` (Windows) is untested.
