# Tests

Headless checks with `v32shot` / `v32peek` of v32sim (screenshots as `.ppm`).

    cd tests
    v32shot ../bin/V32BIOS.v32 carts/snake.v32 scripts/setup.script /tmp/s 140 175
    v32peek ../bin/V32BIOS.v32 carts/frames.v32 scripts/boot.script 500 4190208 4096

`tools/kbdscript.py "20:+LCTRL 22:+s 24:-s 26:-LCTRL"` writes a script of v32kbd events (frame:+KEY / frame:-KEY).

| script | does |
|--------|------|
| boot | nothing: POST, then boot |
| f8 | F8 at frame 40: the boot menu |
| setup | CTRL+S, ESC (skip the memory test), then through SETUP |

| cart | purpose |
|------|---------|
| snake.v32 | a real cartridge that boots |
| frames.c | draws every frame; after the hand-over RAM is zero except the cartridge's own words |
| divz.c | division by zero: the error screen |

Other checks: `python3 tools/check_regions.py` (texture regions), `-DMEMTEST_FAULT_AT` build (failure path),
building with `TEST_NO_CART` defined in `inc/config.hpp` (the "No bootable device" screen).
