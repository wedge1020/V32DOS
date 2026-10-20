#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// ui.hpp - drawing: text cells, rectangles, frames, the logos
//
// Everything is drawn from the BIOS texture (texture -1). Coordinates are either
// PIXELS (x, y: the screen is 640x360) or CELLS (col, row: 64x18 cells of 10x20, one
// per character of the font). A "color" is a Vircon32 color, 0xAABBGGRR (defines.hpp).
//
// Nothing is kept between frames: a screen is drawn from scratch every frame.
//
////////////////////////////////////////////////////////////////////////////////////////

void  ui_begin     (void);                                  // texture, blending, scale, angle
void  ui_clear     (int color);
void  ui_fill      (int x, int y, int w, int h, int color); // solid pixels
void  ui_cells     (int col, int row, int w, int h, int color);
void  ui_char      (int col, int row, int character, int color);
void  ui_text      (int col, int row, int *string, int color);
void  ui_text_at   (int x, int y, int *string, int color);  // pixel position
void  ui_center    (int row, int *string, int color);       // centered on the screen
void  ui_lines     (int col, int row, int *string, int color);  // \n starts a new row
void  ui_hrule     (int col, int row, int width, int color);
void  ui_frame     (int col, int row, int width, int height, int color);
void  ui_bar       (int col, int row, int width, int *string, int color, int background);
void  ui_logo      (int x, int y, float scale);             // V32 and the sideways BIOS
void  ui_wordmark  (int x, int y, float scale);             // the Vircon32 logo
int   ui_length    (int *string);
