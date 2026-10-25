# v32DOS
A Vircon32 DOS for fun and profit

See [BYTEADDR.md](BYTEADDR.md) for `DEVICE=BYTEADDR.SYS` in `CONFIG.SYS`: byte addressing, four times the room.

See [COMMAND.md](COMMAND.md) for COMMAND.COM: every command is a file in `C:\DOS`, found along `PATH`.

See [BOOT.md](BOOT.md) for partitioned memory cards (`MEM:` .. `MEM4:`), the boot sector the BIOS looks for and boot images (`SYS`).

See [SPACESAVE.md](SPACESAVE.md) for `DEVICE=SPACESAVE.SYS`: compressed volumes (`FORMAT MEM2: /S`).

See [MODULES.md](MODULES.md) for loadable modules: drivers and programs that are code read from a file at run time (`BYTEADDR.SYS` is one), and `tools/v32mod`, which builds them.

## Building

    make              # the cartridge (bin/v32dos.v32) and the host tools
    make full         # everything: that, and V32BIOS with V32DOS linked in (bin/V32BIOS.v32)
    make bios         # only V32BIOS (the whole chain: modules, ROM volume, BIOS, kernel); same as `make V32BIOS`
    make bios-install # build V32BIOS and copy it to $(EMU)/Bios (default /usr/local/Vircon32/Emulator)
    make version V=today BV=1.01   # show / set and stamp the V32DOS (and V32BIOS) version

Needs `v32cc` (the C compiler), `v32as` (the assembler), `packrom`, `png2vircon`, `wav2vircon`, `python3` and a C compiler in the PATH;
The stock `compile`/`assemble` and `v32c++` are **not** used any more: V32BIOS was ported from C++ to plain C on 2026-10-25 (the old sources are in `attic/`). V32DOS includes `<v32libc.c>` (the terminal, printf, malloc, the on-screen keyboard) from the v32cxx project's `libc/`: `V32CXX_LIBC`
names that directory. `make bootstrap BOOT=v32dos-bootstrap-YYYYMMDD.tar.gz` builds the whole toolchain from one archive (see [BOOTSTRAP.md](docs/BOOTSTRAP.md)),
then `. tools/env.sh`. What v32cc does differently from v32c++ and the stock tools: [V32CC.md](docs/V32CC.md).
The V32DOS version is `DOS_VERSION` in `v32dos.c` (the only place to edit; `make version` stamps the comment in `mod/dosapi.h`).

