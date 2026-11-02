# v32DOS
A Vircon32 DOS for fun and profit

See [BYTEADDR.md](BYTEADDR.md) for `DEVICE=BYTEADDR.SYS` in `CONFIG.SYS`: byte addressing, four times the room.

See [COMMAND.md](COMMAND.md) for COMMAND.COM: every command is a file in `C:\DOS`, found along `PATH`.

See [BOOT.md](BOOT.md) for partitioned memory cards (`MEM:` .. `MEM8:`), the boot sector the BIOS looks for and boot images (`SYS`).

See [SPACESAVE.md](SPACESAVE.md) for `DEVICE=SPACESAVE.SYS`: compressed volumes (`FORMAT MEM2: /S`).

See [MODULES.md](MODULES.md) for loadable modules: drivers and programs that are code read from a file at run time (`BYTEADDR.SYS` is one), and `tools/v32mod`, which builds them.

## Building

    make              # the cartridge (bin/V32DOS.v32) and the host tools
    make full         # everything: that, and V32BIOS with V32DOS linked in (bin/V32BIOS.v32)
    make bios         # only V32BIOS (the whole chain: modules, ROM volume, BIOS, kernel); same as `make V32BIOS`
    make opt          # the optimized cart (bin/V32DOSOpt.v32): v32opt -O2 on the kernel and the modules (OPT=-O3, -Os ...);
                      # v32cc gets the same -O level and writes its hints for v32opt (docs/HINTS.md in v32cc); NOHINTS=1 leaves them out
    make bios-opt     # the optimized V32BIOS (bin/V32BIOSOpt.v32); needs v32opt (in the bootstrap)
    make bios-install # build V32BIOS and copy it to $(EMU)/Bios (default /usr/local/Vircon32/Emulator)
    make version V=today BV=1.01   # show / set and stamp the V32DOS (and V32BIOS) version

Needs `v32cc` (the C compiler), `v32as` (the assembler), `packrom`, `png2vircon`, `wav2vircon`, `python3` and a C compiler in the PATH;
The stock `compile`/`assemble` and `v32c++` are **not** used any more: V32BIOS was ported from C++ to plain C on 2026-10-25 (the old sources are in `attic/`). Since 2026-10-25 V32DOS builds with `v32cc --hosted`: the terminal (`<v32term.h>`), printf, malloc and the on-screen keyboard come from v32cc's own libc, and nothing of v32cxx's libc is compiled in. `make bootstrap BOOT=V32DOS-bootstrap-YYYYMMDD.tar.gz` builds the whole toolchain from one archive (see [BOOTSTRAP.md](docs/BOOTSTRAP.md)),
then `. tools/env.sh`. What v32cc does differently from v32c++ and the stock tools: [V32CC.md](docs/V32CC.md).
The V32DOS version is `DOS_VERSION` in `V32DOS.c` (the only place to edit; `make version` stamps the comment in `mod/dosapi.h`).


## Tests
`sh tests/run.sh [CART [BIOS]]` types `tests/session1.txt` into the cartridge on a v32kbd in `v32sim --batch` and compares the screen dumps with `tests/golden/`
(`tests/golden-v32bios/` with `bin/V32BIOS.v32` as the BIOS; `-u` rewrites them). The session is a script, not a list of frame counts: every command is
done when the shell prints its prompt again (v32sim breaks on `dos_print_prompt`, from `obj/V32DOS.asm.sym`), a command that asks something waits for its text
(`{(Y/N)?$}format ram:`), and `=TEXT` lines are checks on the screen that fail the run (exit status 1, diagnostic on stderr). Format: `tests/mkcmd.py`.

## Profiling
`python3 tools/profile.py basic|asm [CART]` runs BASIC.COM on `examples/BENCH.BAS` or ASM.COM on a 103 KB assembly file in `v32sim` and says where the
instructions go, by kernel and module function (`tools/profile.py` has the details; `obj/profile/` gets the results). Compare `make opt` and
`make opt NOHINTS=1` by copying the cart and its `.asm.sym` / `.vbin.debug` from `obj/` under another name between the two builds.
