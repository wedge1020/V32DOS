# v32DOS
A Vircon32 DOS for fun and profit

See [BYTEADDR.md](BYTEADDR.md) for `DEVICE=BYTEADDR.SYS` in `CONFIG.SYS`: byte addressing, four times the room.

See [COMMAND.md](COMMAND.md) for COMMAND.COM: every command is a file in `C:\DOS`, found along `PATH`.

See [BOOT.md](BOOT.md) for partitioned memory cards (`MEM:` .. `MEM4:`), the boot sector the BIOS looks for and boot images (`SYS`).

See [SPACESAVE.md](SPACESAVE.md) for `DEVICE=SPACESAVE.SYS`: compressed volumes (`FORMAT MEM2: /S`).

See [MODULES.md](MODULES.md) for loadable modules: drivers and programs that are code read from a file at run time (`BYTEADDR.SYS` is one), and `tools/v32mod`, which builds them.
