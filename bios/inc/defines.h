#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// defines.h - constants shared by every part of V32BIOS: screen geometry, the
//               regions of the BIOS texture, glyph codes, colors, key codes and
//               address ranges.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  TRUE                    1
#define  FALSE                   0

////////////////////////////////////////////////////////////////////////////////////////
//
// the screen is 640x360. Text is drawn at the font's own size, 10x20 pixels, so every
// glyph is shown pixel for pixel: a grid of 64 columns by 18 rows.
//
#define  SCREEN_W                640
#define  SCREEN_H                360
#define  CELL_W                  10
#define  CELL_H                  20
#define  COLS                    64
#define  ROWS                    18

////////////////////////////////////////////////////////////////////////////////////////
//
// I/O ports that have no function in the C library
//
#define  PORT_CAR_CONNECTED      0x500
#define  PORT_CAR_ROMSIZE        0x501
#define  PORT_CAR_TEXTURES       0x502
#define  PORT_CAR_SOUNDS         0x503
#define  PORT_MEM_CONNECTED      0x600

////////////////////////////////////////////////////////////////////////////////////////
//
// address ranges
//
#define  ADDR_RAM_FIRST          0x00000000
#define  RAM_WORDS               0x00400000     // 4M words = 4096 kW
#define  RAM_KWORDS              4096
#define  ADDR_RAM_LAST           0x003FFFFF
#define  ADDR_CART_START         0x20000000
#define  ADDR_MEMCARD            0x30000000
#define  MEMCARD_WORDS           0x00040000     // 256 kW
#define  MEMCARD_KWORDS          256
#define  CPU_MHZ                 15

////////////////////////////////////////////////////////////////////////////////////////
//
// THE REGIONS OF THE BIOS TEXTURE (assets/BiosTexture.png, 480x328)
//
// The texture is drawn with every region outlined by a 1-pixel magenta frame. A
// region is the area INSIDE its frame; tools/check_regions.py verifies every
// rectangle below against the pixels of the PNG. All regions have their hotspot at
// their top left, so drawing "at x,y" puts the top left corner there.
//
//   0 - 255   the text font: 32 columns x 8 rows of 10x20 cells, region = character code
//             (x 1..320, y 22..181). Codes 14-31 are the drawing characters, see GLYPH_*.
//   256       one white pixel               (469,29)       a scalable solid color
//   309       a 2x2 white square            (469,26)-(470,27)
//   302       "32-BIT VIRTUAL CONSOLE"      (1,1)-(440,20)
//   308       small arrow, up and right     (444,1)-(471,24)
//   307       large arrow, down             (444,26)-(467,85)
//   304       gamepad                       (322,22)-(442,114)
//   305       cartridge                     (322,116)-(403,189)
//   306       memory card, upright          (405,116)-(443,166)
//   314       memory card, flat (inserting) (405,168)-(436,188)
//   300       "Vircon32" logo, all of it    (1,183)-(278,238)
//   310       its V                         (1,183)-(54,238)
//   315       its "ircon"                   (55,183)-(188,238)
//   311       its "32"                      (190,183)-(278,238)
//   301       the green bar under the logo  (1,240)-(278,247)
//   303       the console                   (280,191)-(478,326)
//
// 312 and 313 are the magenta frame lines themselves (a 1x51 vertical and a 81x1
// horizontal piece of them), which debuggerBIOS-ng uses as divider rules; V32BIOS
// defines them too so that the two BIOSes number their regions alike.
//
#define  first_region_font       0
#define  region_white_pixel      256
#define  region_logo_letters     300
#define  region_logo_line        301
#define  region_subtitle         302
#define  region_console          303
#define  region_gamepad          304
#define  region_cartridge        305
#define  region_memory_card      306
#define  region_large_arrow      307
#define  region_small_arrow      308
#define  region_white_square     309
#define  region_logo_v           310
#define  region_logo_32          311
#define  region_divider_v        312
#define  region_divider_h        313
#define  region_memory_card_flat 314
#define  region_logo_ircon       315

////////////////////////////////////////////////////////////////////////////////////////
//
// the font's drawing characters (the BIOS font has them in codes 14-31)
//
#define  GLYPH_DOTTED_BOX        14
#define  GLYPH_BOX               15
#define  GLYPH_SHADE_1           17     // light
#define  GLYPH_SHADE_2           18
#define  GLYPH_SHADE_3           19
#define  GLYPH_BLOCK             20     // solid
#define  GLYPH_H                 21     // ─
#define  GLYPH_V                 22     // │
#define  GLYPH_CORNER_SE         23     // ┘  (lines go up and left: the BOTTOM RIGHT corner)
#define  GLYPH_CORNER_NE         24     // ┐  (top right)
#define  GLYPH_CORNER_NW         25     // ┌  (top left)
#define  GLYPH_CORNER_SW         26     // └  (bottom left)
#define  GLYPH_TEE_E             27     // ├  (a line leaves to the east)
#define  GLYPH_TEE_W             28     // ┤
#define  GLYPH_TEE_N             29     // ┴
#define  GLYPH_TEE_S             30     // ┬
#define  GLYPH_CROSS             31     // ┼

////////////////////////////////////////////////////////////////////////////////////////
//
// colors. Vircon32 colors are 0xAABBGGRR (alpha, BLUE, green, RED): color_red is
// 0xFF0000FF. Each value below says its RGB in a comment so nobody has to decode it.
// The font is white, so a glyph takes the color it is multiplied by.
//
#define  COLOR_BG                0xFFA80000   // RGB 0,0,168     the setup screen's blue
#define  COLOR_BG_DEEP           0xFF700000   // RGB 0,0,112     behind popups
#define  COLOR_FRAME             0xFFFFFF55   // RGB 85,255,255  cyan lines
#define  COLOR_TEXT              0xFFFFFFFF   // RGB 255,255,255
#define  COLOR_DIM               0xFFC8A0A0   // RGB 160,160,200 labels, hints
#define  COLOR_VALUE             0xFF55FFFF   // RGB 255,255,85  settings' values
#define  COLOR_TITLE             0xFF55FFFF   // RGB 255,255,85
#define  COLOR_BAR               0xFF0000C0   // RGB 192,0,0     the highlight bar
#define  COLOR_BAR_TEXT          0xFFFFFFFF
#define  COLOR_OK                0xFF55FF55   // RGB 85,255,85
#define  COLOR_WARN              0xFF00AAFF   // RGB 255,170,0
#define  COLOR_BAD               0xFF5555FF   // RGB 255,85,85
#define  COLOR_POST_BG           0xFF000000
#define  COLOR_POST_TEXT         0xFFC8C8C8   // RGB 200,200,200
#define  COLOR_POST_BRIGHT       0xFFFFFFFF
#define  COLOR_POST_HINT         0xFFFFFF55   // RGB 85,255,255
#define  COLOR_ERROR_BG          0xFF8D4130   // RGB 48,65,141 (as debuggerBIOS-ng's error screen)
#define  COLOR_GREY              0xFFA08080   // RGB 128,128,160

////////////////////////////////////////////////////////////////////////////////////////
//
// keys. The v32kbd key codes (docs/V32IO.md in v32cxx) that the BIOS looks at, and the
// "logical" keys the input layer hands out. Ordinary keys come through as their
// character ('a', '0', '+', ...); the rest are:
//
#define  KEY_NONE                0
#define  KEY_UP                  1
#define  KEY_DOWN                2
#define  KEY_LEFT                3
#define  KEY_RIGHT               4
#define  KEY_CAPSLOCK            5
#define  KEY_LSHIFT              6
#define  KEY_RSHIFT              7
#define  KEY_BACKSPACE           8
#define  KEY_TAB                 9
#define  KEY_LCTRL               10
#define  KEY_RCTRL               11
#define  KEY_LALT                12
#define  KEY_ENTER               13
#define  KEY_F1                  14     // F1..F12 are 14..25
#define  KEY_F2                  15
#define  KEY_F3                  16
#define  KEY_F4                  17
#define  KEY_F5                  18
#define  KEY_F6                  19
#define  KEY_F7                  20
#define  KEY_F8                  21
#define  KEY_F9                  22
#define  KEY_F10                 23
#define  KEY_F11                 24
#define  KEY_F12                 25
#define  KEY_RALT                26
#define  KEY_ESCAPE              27
#define  KEY_LGUI                28
#define  KEY_RGUI                29
#define  KEY_PAGE_HIGH           30     // codepage prefixes: the next event is the payload
#define  KEY_PAGE_LOW            31     // of a typed character, not a key
#define  KEY_DELETE              127

// made by the input layer (above the 7-bit key codes, so nothing can collide)
#define  KEY_SETUP               0x100  // CTRL+S
#define  KEY_BOOTMENU            0x101  // CTRL+B
#define  KEY_PAD_START           0x110  // gamepad buttons that are not a keyboard key
#define  KEY_PAD_A               0x111
#define  KEY_PAD_B               0x112
#define  KEY_PAD_X               0x113
#define  KEY_PAD_Y               0x114
#define  KEY_PLUS                0x120  // '+', '=' and the gamepad's R
#define  KEY_MINUS               0x121  // '-' and the gamepad's L

////////////////////////////////////////////////////////////////////////////////////////
//
// v32kbd protocol: the keyboard's latest event, shown as the 11 controls of a gamepad
// (bit n = control n: Left, Right, Up, Down, Start, A, B, X, Y, L, R)
//
#define  KBD_STROBE              3      // Left | Right: alternates with every event
#define  KBD_PRESSED             4      // Up: the event is a press (else a release)
#define  KBD_CODE_SHIFT          4      // the key code starts at Start (bit 4)
#define  KBD_CODE_MASK           127
#define  KBD_PAGE_TIMEOUT        30     // frames a codepage prefix waits for its payload

////////////////////////////////////////////////////////////////////////////////////////
//
// what POST decides, and what the boot devices are
//
#define  POST_BOOT               0
#define  POST_SETUP              1
#define  POST_BOOTMENU           2

#define  DEV_NONE                0      // "Disabled"
#define  DEV_CART                1      // CART:  the cartridge
#define  DEV_MEM                 2      // MEM:   the memory card
#define  DEV_ROM                 3      // BIOS:  the V32DOS kernel in this BIOS (romvol.c), if it has one
#define  DEV_HOST                4      // DISK:  a v32dev host disk (hostdev.c): the boot image in its boot sector
#define  NUM_DEVICES             5

// what trying a boot device gives
#define  BOOT_OK                 0      // (never seen: the cartridge is running)
#define  BOOT_ABSENT             1      // nothing in the slot
#define  BOOT_NO_SECTOR          2      // the card is there but has no boot sector
#define  BOOT_NOT_TRIED          3      // disabled in SETUP, or not reached
#define  BOOT_NO_IMAGE           4      // a partitioned card whose boot sector holds no boot image
#define  BOOT_BAD_IMAGE          5      // the boot image failed a check (size, checksum, addresses)

////////////////////////////////////////////////////////////////////////////////////////
//
// the memory card's layout (docs/BOOT.md; this is "layout v4", the one v32DOS makes)
//
#define  CARD_MAGIC              0x56334446     // "V3DF", word 20
#define  CARD_VERSION_PART       4              // word 21: a partitioned card
#define  CARD_SETTINGS_AT        24             // the settings block (words 24-87)
#define  CARD_SETTINGS_WORDS     64
#define  CARD_SETTINGS_MAX       56             // settings that fit in it
#define  CARD_SETTINGS_MAGIC     0x43323356     // "V32C"
#define  CARD_BOOT_AT            88             // the boot sector (word 22 says so)
#define  CARD_BOOT_HEADER        136            // its header and partition table
#define  CARD_BOOT_AREA          4096           // its largest size
#define  CARD_BOOT_MAGIC         0x42323356     // "V32B"
#define  CARD_PARTS              16             // entries of the partition table (in the boot sector at word 8, 8 words each)
#define  CARD_PART_AT            8
#define  CARD_PART_WORDS         8
#define  CARD_PART_DFS           1              // type 1: a V32DOS volume
#define  BOOT_HINT_DISK          0x80000000     // in the ROM volume address left for V32DOS: boot from DISK: (docs/BOOT.md)
#define  BOOT_HINT_NOHDD         0x40000000     // ...and: the Hard Drive Sounds setting is off (V32DOS makes none)
#define  CARD_PART_BOOT          3              // type 3: a boot image area: CARD_IMG_HEADER words like the sector's, then the payload
#define  CARD_PART_NIX           4              // type 4: a v32nix volume (the BIOS never reads or writes it; nothing uses this name yet)
#define  CARD_IMG_HEADER         8
#define  CARD_PART_FIRST         4184           // no partition lies below this
#define  CARD_USABLE_WORDS       245760         // the card's last 16384 words belong to v32dev
#define  BOOT_LOAD_ADDRESS       0x00001000     // where a relocatable boot image is put
#define  BOOT_LOAD_LIMIT         0x003FF000     // below the BIOS's stack
