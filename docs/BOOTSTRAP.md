# Bootstrap: getting a fresh session (or machine) building V32DOS

The sandbox where V32DOS is developed is ephemeral: nothing survives a new chat except the attachments. So the toolchain is
rebuilt from sources every session, from ONE slim archive, `v32dos-bootstrap-<date>.tar.gz` (about 3.4 MB), the same idea as
v32nix's bootstrap.

## Starting a session
Attach `v32dos-bootstrap-<date>.tar.gz` and the latest `v32dos-project.zip`, then:

    unzip v32dos-project.zip && cd v32dos-project
    make bootstrap BOOT=/path/to/v32dos-bootstrap-<date>.tar.gz     # ~80 s, builds toolchain/
    . tools/env.sh                                                   # PATH, V32CXX_LIBC, V32DOS_BIOS
    make full                                                        # cart + 28 modules + V32BIOS (~5 s)
    sh tests/run.sh                                                  # headless DOS session vs tests/golden

Needs: cc and g++ (C++17), make, python3, libpng-dev and libreadline-dev. Not needed: flex/bison (generated sources are in the
archive), SDL2 (a Python `wav2vircon` stand-in is installed when it is missing).

## What is in the archive
| `src/` | from | used for |
|---|---|---|
| `v32cc` | v32cc-project.zip | the C compiler and its ISO libc (built by `tools/bootstrap.sh`) |
| `v32as` | v32as-project.zip + `gen/` | `v32as`, `v32ld`; `gen/` is flex/bison output so only cc is needed |
| `v32cxx` | v32cxx-project.zip, no demos/translations | `libc/` (`<v32libc.c>`; its v32c++ transpiler is no longer built), `tools/vircon32` runners |
| `ComputerSoftware` | official Vircon32 sources | `packrom`, `png2vircon`, `v32run/shot/peek`, StandardBios |
| `v32sim` | v32sim + `gen/` | debugger/simulator used by `tests/run.sh` |

`MANIFEST.txt` records the sha256 of each source zip. Deliberately left out: binaries, the GUI emulator, v32io, v32nix, demos.

## Re-cutting it
When an upstream project changes, put the new zips in a directory and run

    tools/make-bootstrap.sh --from v32dos-bootstrap-OLD.tar.gz DIR [NEW.tar.gz]

Projects missing from DIR are carried over from `--from` (a v32nix bootstrap works too: same `src/<name>/` layout). Cutting
`v32as`/`v32sim` from a zip needs flex and bison once, to produce `gen/` (in this sandbox flex was built from source into
`/opt/flex`; `tools/env.sh` adds it to PATH when present).

## Toolchain layout (toolchain/)
`bin/` holds the tools; `inc` (or `include`, in older v32cc) and `lib` are symlinks into `src/v32cc` (v32cc finds its headers and libc next to itself);
`libc` is `src/v32cxx/libc`, which `V32CXX_LIBC` and the Makefile use for `#include <v32libc.c>`.

## Known sandbox limits
`wav2vircon` here is the Python stand-in; the real one needs SDL2. `Make.bat` (Windows) is untested.
