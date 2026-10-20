# BiosTexture.png: the regions V32BIOS defines

The BIOS texture (id -1) is `assets/BiosTexture.png`, 480x328 pixels: every sprite is framed in magenta, and
every region lies against its frame, covering all of the sprite's opaque pixels and none of the frame. All
regions are defined by `init_regions()` in `src/regions.cpp`, hotspot at the top left, and
`tools/check_regions.py` verifies the table below against the picture's pixels (`--map` writes `regions.png`).

The 256 font cells (ids 0-255) are one 10x20 cell each, in a matrix of 32 columns x 8 rows starting at
(1,22), 1 pixel apart; the ids are the character codes. The drawing characters the UI uses are 14-31:
the box and shade glyphs, the lines `H` 21 and `V` 22, the corners 23-26, the tees 27-30 and the cross 31.

| id | name | x0 | y0 | x1 | y1 | size |
|---:|------|---:|---:|---:|---:|------|
| 256 | `region_white_pixel` | 469 | 29 | 469 | 29 | 1x1 |
| 309 | `region_white_square` | 469 | 26 | 470 | 27 | 2x2 |
| 302 | `region_subtitle` | 1 | 1 | 440 | 20 | 440x20 |
| 308 | `region_small_arrow` | 444 | 1 | 471 | 24 | 28x24 |
| 307 | `region_large_arrow` | 444 | 26 | 467 | 85 | 24x60 |
| 304 | `region_gamepad` | 322 | 22 | 442 | 114 | 121x93 |
| 305 | `region_cartridge` | 322 | 116 | 403 | 189 | 82x74 |
| 306 | `region_memory_card` | 405 | 116 | 443 | 166 | 39x51 |
| 314 | `region_memory_card_flat` | 405 | 168 | 436 | 188 | 32x21 |
| 303 | `region_console` | 280 | 191 | 478 | 326 | 199x136 |
| 300 | `region_logo_letters` | 1 | 183 | 278 | 238 | 278x56 |
| 310 | `region_logo_v` | 1 | 183 | 54 | 238 | 54x56 |
| 315 | `region_logo_ircon` | 55 | 183 | 188 | 238 | 134x56 |
| 311 | `region_logo_32` | 190 | 183 | 278 | 238 | 89x56 |
| 301 | `region_logo_line` | 1 | 240 | 278 | 247 | 278x8 |
| 312 | `region_divider_v` | 0 | 0 | 0 | 50 | 1x51 |
| 313 | `region_divider_h` | 0 | 0 | 80 | 0 | 81x1 |
