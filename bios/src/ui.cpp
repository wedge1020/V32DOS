////////////////////////////////////////////////////////////////////////////////////////
//
// ui.cpp - drawing. See ui.hpp.
//
////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////
//
// ui_begin(): select the BIOS texture and put the drawing state in order. Called at the
// start of every frame.
//
void ui_begin (void)
{
    select_texture     (-1);
    set_blending_mode  (blending_alpha);
    set_multiply_color (color_white);
    set_drawing_scale  (1.0, 1.0);
    set_drawing_angle  (0.0);
}

void ui_clear (int color)
{
    clear_screen (color);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// ui_fill(): a solid rectangle of pixels: the one white pixel of the texture, scaled up
//
void ui_fill (int x, int y, int w, int h, int color)
{
    if ((w <= 0) || (h <= 0))
    {
        return;
    }

    select_region         (region_white_pixel);
    set_multiply_color    (color);
    set_drawing_scale     ((float) w, (float) h);
    draw_region_zoomed_at (x, y);
    set_drawing_scale     (1.0, 1.0);
}

void ui_cells (int col, int row, int w, int h, int color)
{
    ui_fill (col * CELL_W, row * CELL_H, w * CELL_W, h * CELL_H, color);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// text: one font character (= one region) per cell
//
void ui_char (int col, int row, int character, int color)
{
    set_multiply_color (color);
    select_region      (character);
    draw_region_at     (col * CELL_W, row * CELL_H);
}

void ui_text_at (int x, int y, int *string, int color)
{
    set_multiply_color (color);
    while (*string)
    {
        select_region  (*string);
        draw_region_at (x, y);
        x              = x + CELL_W;
        string         = string + 1;
    }
}

void ui_text (int col, int row, int *string, int color)
{
    ui_text_at (col * CELL_W, row * CELL_H, string, color);
}

int ui_length (int *string)
{
    int  length    = 0;

    while (string[length])
    {
        length     = length + 1;
    }
    return length;
}

void ui_center (int row, int *string, int color)
{
    ui_text ((COLS - ui_length (string)) / 2, row, string, color);
}

// several lines, split at \n (which the BIOS font draws as a picture, so it is never drawn)
void ui_lines (int col, int row, int *string, int color)
{
    int  x         = col * CELL_W;
    int  y         = row * CELL_H;

    set_multiply_color (color);
    while (*string)
    {
        if (*string == 10)
        {
            x      = col * CELL_W;
            y      = y + CELL_H;
        }
        else
        {
            select_region  (*string);
            draw_region_at (x, y);
            x      = x + CELL_W;
        }
        string     = string + 1;
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// ui_hrule(), ui_frame(): lines made of the font's drawing characters
//
void ui_hrule (int col, int row, int width, int color)
{
    int  index     = 0;

    for (index     = 0;
         index    <  width;
         index     = index + 1)
    {
        ui_char (col + index, row, GLYPH_H, color);
    }
}

void ui_frame (int col, int row, int width, int height, int color)
{
    int  index     = 0;

    ui_hrule (col + 1, row,              width - 2, color);
    ui_hrule (col + 1, row + height - 1, width - 2, color);

    for (index     = 1;
         index    <  (height - 1);
         index     = index + 1)
    {
        ui_char (col,             row + index, GLYPH_V, color);
        ui_char (col + width - 1, row + index, GLYPH_V, color);
    }

    ui_char (col,             row,              GLYPH_CORNER_NW, color);
    ui_char (col + width - 1, row,              GLYPH_CORNER_NE, color);
    ui_char (col,             row + height - 1, GLYPH_CORNER_SW, color);
    ui_char (col + width - 1, row + height - 1, GLYPH_CORNER_SE, color);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// ui_bar(): a line of text on a colored bar `width` cells wide (a menu's highlight)
//
void ui_bar (int col, int row, int width, int *string, int color, int background)
{
    ui_cells (col, row, width, 1, background);
    ui_text  (col, row, string, color);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// ui_logo(): the V32BIOS logo, as in debuggerBIOS-ng: the logo's V and 32 overlapped,
// and "BIOS" turned on its side beside them. At scale 1.0 it is about 95x58 pixels.
//
void ui_logo (int x, int y, float scale)
{
    float  half    = 0.5 * scale;
    int    lx      = x + (int) (64.0 * scale);

    set_multiply_color (color_white);

    select_region         (region_logo_v);
    set_drawing_scale     (half, half);
    draw_region_zoomed_at (x, y);
    select_region         (region_logo_32);
    draw_region_zoomed_at (x + (int) (20.0 * scale), y);

    // "BIOS" on its side, reading upwards: each letter is stretched, turned 270 degrees
    // (4.712389 rad) and set down a little higher than the one before it
    set_drawing_scale     (0.75 * scale, 1.5 * scale);
    set_drawing_angle     (4.712389);
    select_region         ('B');
    draw_region_rotozoomed_at (lx, y + (int) (30.0 * scale));
    select_region         ('I');
    draw_region_rotozoomed_at (lx, y + (int) (24.0 * scale));
    select_region         ('O');
    draw_region_rotozoomed_at (lx, y + (int) (16.0 * scale));
    select_region         ('S');
    draw_region_rotozoomed_at (lx, y + (int) (8.0  * scale));

    set_drawing_angle     (0.0);
    set_drawing_scale     (1.0, 1.0);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// ui_wordmark(): the Vircon32 logo (278x56 at scale 1.0)
//
void ui_wordmark (int x, int y, float scale)
{
    set_multiply_color    (color_white);
    select_region         (region_logo_letters);
    set_drawing_scale     (scale, scale);
    draw_region_zoomed_at (x, y);
    set_drawing_scale     (1.0, 1.0);
}
