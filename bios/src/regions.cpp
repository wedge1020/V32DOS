////////////////////////////////////////////////////////////////////////////////////////
//
// regions.cpp - defines EVERY region of the BIOS texture
//
// A Vircon32 BIOS has one texture (selected as texture -1) and no region is defined
// until the BIOS defines it. This is the complete table; tools/check_regions.py reads
// the DEFINE_REGION lines below and checks them against the pixels of
// assets/BiosTexture.png: every rectangle must sit exactly inside one of the
// texture's magenta frames, and no opaque pixel of the texture may be left outside
// every region. Keep the lines in this exact shape (one per line, plain numbers).
//
// Hotspots are all at the top left of the region, so a region drawn "at x,y" has its
// top left corner there. See defines.hpp for what each region is.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  DEFINE_REGION(id, x0, y0, x1, y1)   select_region (id); define_region_topleft (x0, y0, x1, y1);

void init_regions (void)
{
    select_texture (-1);

    // the font: 32 x 8 cells of 10x20, region = character code. The hotspot given is that
    // of the first cell (its top left corner); the others follow. No gap between cells.
    define_region_matrix (first_region_font, 1, 22, 10, 41, 1, 22, 32, 8, 0);

    // solid colors
    DEFINE_REGION (region_white_pixel,       469,  29, 469,  29)
    DEFINE_REGION (region_white_square,      469,  26, 470,  27)

    // the picture elements
    DEFINE_REGION (region_subtitle,            1,   1, 440,  20)
    DEFINE_REGION (region_small_arrow,       444,   1, 471,  24)
    DEFINE_REGION (region_large_arrow,       444,  26, 467,  85)
    DEFINE_REGION (region_gamepad,           322,  22, 442, 114)
    DEFINE_REGION (region_cartridge,         322, 116, 403, 189)
    DEFINE_REGION (region_memory_card,       405, 116, 443, 166)
    DEFINE_REGION (region_memory_card_flat,  405, 168, 436, 188)
    DEFINE_REGION (region_console,           280, 191, 478, 326)

    // the Vircon32 logo, whole and in parts
    DEFINE_REGION (region_logo_letters,        1, 183, 278, 238)
    DEFINE_REGION (region_logo_v,              1, 183,  54, 238)
    DEFINE_REGION (region_logo_ircon,         55, 183, 188, 238)
    DEFINE_REGION (region_logo_32,           190, 183, 278, 238)
    DEFINE_REGION (region_logo_line,           1, 240, 278, 247)

    // pieces of the texture's own frame lines, usable as rules
    DEFINE_REGION (region_divider_v,           0,   0,   0,  50)
    DEFINE_REGION (region_divider_h,           0,   0,  80,   0)
}
