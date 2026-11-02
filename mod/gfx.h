/* ****************************************************************************
 *  mod/gfx.h -- the pixel screen behind BASIC's SCREEN, PSET, LINE, CIRCLE...
 *
 *  What it is: QBasic's EGA screen (SCREEN 9: 640x350, 16 attributes out of
 *  a 64 colour palette), drawn on the Vircon32's 640x360 screen.
 *
 *  How: the Vircon32 GPU has no pixel access, only textured quads, and its
 *  frame buffer keeps what was drawn (v32term relies on that too). So every
 *  drawing operation is sent to the GPU at once, as solid rectangles: a 1x1
 *  texel of the BIOS solid block, scaled to the width and height wanted and
 *  tinted with the colour. Runs of neighbouring pixels are merged into one
 *  rectangle, so a horizontal line, a box or a flood fill costs a handful of
 *  quads rather than one per pixel.
 *
 *  Because the GPU cannot be read back, the screen is also kept in RAM, one
 *  word per pixel holding its attribute (gfx_fb). POINT, GET, PUT and PAINT
 *  read that copy; PALETTE repaints just the pixels of the attribute that
 *  changed, which is how QBasic's palette registers behave.
 *
 *  Text: PRINT and LOCATE still go through v32term's 80x24 cells, which are
 *  drawn on top of the graphics: a cell is its paper colour (the background
 *  attribute) with the glyph in the ink colour (the foreground attribute).
 *  Graphics and text are two layers here, so GET does not see text, and a
 *  PUT does not erase it. QBasic's text is part of the picture; for the
 *  games this is meant for (text in the sky, a prompt line) it makes no
 *  difference.
 *
 *  Part of BASIC.COM (mod/basic.c includes it): the video calls are the SDK's, the
 *  terminal's colours and cells are reached through the API (os->term_ink,
 *  term_paper_set, term_text_blank, term_text_repaint, term_redraw).
 * ****************************************************************************/

#define GFX_W        640
#define GFX_H        350            /* QBasic's EGA height; the screen has 360 */
#define GFX_REG_DOT  1536           /* our region id on the BIOS texture */
#define GFX_STACK    1536           /* PAINT: pending (x, y) seeds */

/* The default shape of a CIRCLE: its vertical radius over its horizontal one.
 * QBasic's 0.729 compensates for EGA's tall pixels on a 4:3 monitor; this
 * console's pixels are square, so 1.0 gives round circles. */
#define GFX_ASPECT   1.0

static int *gfx_fb = NULL;          /* the attribute of every pixel (GFX_W * GFX_H words, made by the first
                                       graphics statement: most programs never draw) */
static int gfx_mode = 0;            /* 0: text, 9: graphics (SCREEN 9) */
static int gfx_touched = 0;         /* a graphics statement has run: gfx_exit() has work */
static int gfx_ready = 0;           /* the dot region exists, palettes are set up */
static int gfx_pal[16];             /* attribute -> EGA colour (0..63) */
static int gfx_rgb[16];             /* attribute -> Vircon32 colour */
static int gfx_fg = 7;              /* COLOR's foreground attribute */
static int gfx_bg = 0;              /* ...and background */
static int gfx_clean = 0;           /* what gfx_fb holds outside the dirty rows */
static int gfx_dy0 = 0;             /* rows that may differ from gfx_clean */
static int gfx_dy1 = -1;
static int gfx_ymin[16];            /* per attribute: rows it may appear on */
static int gfx_ymax[16];
static int gfx_term_pal[16];        /* v32term's palette, as found */
static int gfx_stk[GFX_STACK * 2];  /* PAINT's seeds */

/* EGA attributes 0..15 start out as these colours of the 64 */
static int gfx_defpal[16] = {
    0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63
};

/* ---- colours ------------------------------------------------------------ */

/* An EGA colour number: bits 0-2 are blue, green, red; bits 3-5 their
 * secondary (dim) halves. Each primary has four levels, 0 85 170 255. */
static int gfx_ega_rgb(int e)
{
    int r, g, b;

    r = (((e / 4) % 2) * 2 + ((e / 32) % 2)) * 85;
    g = (((e / 2) % 2) * 2 + ((e / 16) % 2)) * 85;
    b = ((e % 2) * 2 + ((e / 8) % 2)) * 85;
    return make_color_rgb(r, g, b);
}

static void gfx_set_attr(int attr, int ega)
{
    gfx_pal[attr] = ega;
    gfx_rgb[attr] = gfx_ega_rgb(ega);
    os->term_ink(attr, gfx_rgb[attr]);         /* text in this attribute */
}

static void gfx_default_palette(void)
{
    int i;

    for (i = 0; i < 16; i++)
        gfx_set_attr(i, gfx_defpal[i]);
}

/* ---- the GPU ---------------------------------------------------------------- */

static int gfx_room(void)
{
    asm { "in R0, GPU_RemainingPixels" }
}

static int gfx_region_x(void)
{
    asm { "in R0, GPU_RegionMinX" }
}

static int gfx_region_y(void)
{
    asm { "in R0, GPU_RegionMinY" }
}

/* A 1x1 region inside the BIOS's solid block (character 20). */
static void gfx_init_dot(void)
{
    int x, y;

    select_texture(-1);
    select_region(20);
    x = gfx_region_x();
    y = gfx_region_y();
    select_region(GFX_REG_DOT);
    define_region(x + 4, y + 10, x + 4, y + 10, x + 4, y + 10);
}

/* One solid rectangle onto the screen. Past its per-frame pixel budget the
 * GPU drops draws silently, so wait for a fresh frame when it runs low. */
static void gfx_gpu_rect(int x, int y, int w, int h, int attr)
{
    int need;

    need = w * h;
    need = need + need / 4 + 32;
    if (gfx_room() < need)
        end_frame();
    select_texture(-1);
    select_region(GFX_REG_DOT);
    set_multiply_color(gfx_rgb[attr]);
    set_drawing_scale(w, h);
    draw_region_zoomed_at(x, y);
    set_multiply_color(color_white);
    set_drawing_scale(1.0, 1.0);
}

/* ---- v32term's cells, as the text layer ------------------------------------ */

/* Every cell empty, and drawn as such: nothing to repaint over the graphics. */
static void gfx_text_blank(void)
{
    os->term_text_blank();
}

/* The screen was redrawn under the text: show every cell with a character
 * in it again. Empty cells stay empty, so the graphics beneath show. */
static void gfx_text_repaint(void)
{
    os->term_text_repaint();
}

/* The text colours follow COLOR: ink is the foreground attribute, paper the
 * background's colour. */
static void gfx_text_colors(void)
{
    v32term_attr(V32TERM_INK(gfx_fg));
    os->term_paper_set(gfx_rgb[gfx_bg]);
}

/* ---- bookkeeping --------------------------------------------------------- */

static void gfx_forget(void)
{
    int i;

    for (i = 0; i < 16; i++) {
        gfx_ymin[i] = GFX_H;
        gfx_ymax[i] = -1;
    }
    gfx_dy0 = GFX_H;
    gfx_dy1 = -1;
}

/* The first graphics statement of a run: set everything up once. */
static int gfx_begin(void)
{
    int i;

    if (gfx_ready)
        return 1;
    gfx_fb = (int *)malloc(GFX_W * GFX_H);
    if (gfx_fb == NULL)
        return 0;
    for (i = 0; i < GFX_W * GFX_H; i++)
        gfx_fb[i] = 0;
    gfx_ready = 1;
    gfx_init_dot();
    for (i = 0; i < 16; i++)
        gfx_term_pal[i] = os->term_ink(i, -1);
    gfx_default_palette();
    gfx_forget();
    gfx_touched = 1;
    gfx_text_colors();
    return 1;
}

static void gfx_note(int attr, int y1, int y2)
{
    if (y1 < gfx_ymin[attr])
        gfx_ymin[attr] = y1;
    if (y2 > gfx_ymax[attr])
        gfx_ymax[attr] = y2;
    if (y1 < gfx_dy0)
        gfx_dy0 = y1;
    if (y2 > gfx_dy1)
        gfx_dy1 = y2;
}

/* Everything on the picture back to the background attribute. */
static void gfx_wipe(int attr)
{
    int y, x, i;

    if (attr == gfx_clean && gfx_dy1 >= gfx_dy0) {
        for (y = gfx_dy0; y <= gfx_dy1; y++) {
            i = y * GFX_W;
            for (x = 0; x < GFX_W; x++)
                gfx_fb[i + x] = attr;
        }
    } else if (attr != gfx_clean) {
        for (i = 0; i < GFX_W * GFX_H; i++)
            gfx_fb[i] = attr;
    }
    gfx_clean = attr;
    gfx_forget();
}

/* ---- pixels ---------------------------------------------------------------- */

/* POINT: the attribute at a pixel, -1 off the screen. */
static int gfx_point(int x, int y)
{
    if (x < 0 || y < 0 || x >= GFX_W || y >= GFX_H)
        return -1;
    if (gfx_fb == NULL)
        return 0;                       /* no graphics statement yet: all background */
    return gfx_fb[y * GFX_W + x];
}

/* Pixels set one after another are collected into straight runs (a row or a
 * column) and drawn as one rectangle. */
static int gfx_rn = 0;              /* pixels in the pending run (0: none) */
static int gfx_rdir = 0;            /* 0 a lone pixel, 1 a row, 2 a column */
static int gfx_rx0, gfx_ry0, gfx_rx1, gfx_ry1, gfx_ra;

static void gfx_run_flush(void)
{
    if (gfx_rn > 0) {
        gfx_gpu_rect(gfx_rx0, gfx_ry0, gfx_rx1 - gfx_rx0 + 1,
                     gfx_ry1 - gfx_ry0 + 1, gfx_ra);
        gfx_rn = 0;
    }
}

static void gfx_plot(int x, int y, int a)
{
    if (x < 0 || y < 0 || x >= GFX_W || y >= GFX_H) {
        gfx_run_flush();
        return;
    }
    gfx_fb[y * GFX_W + x] = a;
    gfx_note(a, y, y);
    if (gfx_rn > 0 && gfx_ra == a) {
        if (x >= gfx_rx0 && x <= gfx_rx1 && y >= gfx_ry0 && y <= gfx_ry1)
            return;                             /* already in the run */
        if (gfx_rdir != 2 && y == gfx_ry0) {
            if (x == gfx_rx1 + 1) {
                gfx_rx1 = x;
                gfx_rdir = 1;
                gfx_rn++;
                return;
            }
            if (x == gfx_rx0 - 1) {
                gfx_rx0 = x;
                gfx_rdir = 1;
                gfx_rn++;
                return;
            }
        }
        if (gfx_rdir != 1 && x == gfx_rx0) {
            if (y == gfx_ry1 + 1) {
                gfx_ry1 = y;
                gfx_rdir = 2;
                gfx_rn++;
                return;
            }
            if (y == gfx_ry0 - 1) {
                gfx_ry0 = y;
                gfx_rdir = 2;
                gfx_rn++;
                return;
            }
        }
    }
    gfx_run_flush();
    gfx_rx0 = x;
    gfx_rx1 = x;
    gfx_ry0 = y;
    gfx_ry1 = y;
    gfx_ra = a;
    gfx_rdir = 0;
    gfx_rn = 1;
}

static void gfx_pset(int x, int y, int a)
{
    gfx_plot(x, y, a);
    gfx_run_flush();
}

/* A filled rectangle (corners in any order, clipped). */
static void gfx_fill(int x1, int y1, int x2, int y2, int a)
{
    int t, x, y, i;

    if (x1 > x2) {
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y1 > y2) {
        t = y1;
        y1 = y2;
        y2 = t;
    }
    if (x2 < 0 || y2 < 0 || x1 >= GFX_W || y1 >= GFX_H)
        return;
    if (x1 < 0)
        x1 = 0;
    if (y1 < 0)
        y1 = 0;
    if (x2 >= GFX_W)
        x2 = GFX_W - 1;
    if (y2 >= GFX_H)
        y2 = GFX_H - 1;
    gfx_run_flush();
    for (y = y1; y <= y2; y++) {
        i = y * GFX_W;
        for (x = x1; x <= x2; x++)
            gfx_fb[i + x] = a;
    }
    gfx_note(a, y1, y2);
    gfx_gpu_rect(x1, y1, x2 - x1 + 1, y2 - y1 + 1, a);
}

/* ---- lines and circles ------------------------------------------------------ */

static void gfx_line(int x1, int y1, int x2, int y2, int a)
{
    int dx, dy, sx, sy, err, e2;

    dx = x2 - x1;
    if (dx < 0)
        dx = -dx;
    dy = y2 - y1;
    if (dy < 0)
        dy = -dy;
    sx = (x1 < x2) ? 1 : -1;
    sy = (y1 < y2) ? 1 : -1;
    err = dx - dy;
    for (;;) {
        gfx_plot(x1, y1, a);
        if (x1 == x2 && y1 == y2)
            break;
        e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x1 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y1 += sy;
        }
    }
    gfx_run_flush();
}

static void gfx_box(int x1, int y1, int x2, int y2, int a)
{
    gfx_line(x1, y1, x2, y1, a);
    gfx_line(x1, y2, x2, y2, a);
    gfx_line(x1, y1, x1, y2, a);
    gfx_line(x2, y1, x2, y2, a);
}

static int gfx_round(float f)
{
    if (f < 0)
        return -(int)(0.5 - f);
    return (int)(f + 0.5);
}

/* A circle or ellipse, or an arc of one: the points of the curve every
 * fraction of a pixel, so it has no gaps. Angles are radians, counter-
 * clockwise from 3 o'clock; an arc whose end is below its start passes
 * through 0. aspect is the vertical radius over the horizontal one. */
static void gfx_circle(int cx, int cy, float r, int a, float a0, float a1,
                       int arc, float aspect)
{
    float rx, ry, span, step, t, big;
    int n, i;

    if (aspect < 0)
        aspect = -aspect;
    if (aspect == 0)
        aspect = 1;
    if (aspect < 1) {
        rx = r;
        ry = r * aspect;
    } else {
        ry = r;
        rx = r / aspect;
    }
    if (!arc) {
        a0 = 0;
        span = 6.2831853;
    } else {
        span = a1 - a0;
        if (span < 0)
            span += 6.2831853;
    }
    big = (rx > ry) ? rx : ry;
    n = (int)(span * big * 1.5) + 8;
    step = span / n;
    for (i = 0; i <= n; i++) {
        t = a0 + step * i;
        gfx_plot(gfx_round(cx + rx * cos(t)), gfx_round(cy - ry * sin(t)), a);
    }
    gfx_run_flush();
}

/* ---- PAINT: a scanline fill ----------------------------------------------------- */

/* Paints the area around (x, y) with colour c, up to pixels of colour
 * border. Returns 0 when the area was too tangled for the seed stack. */
static int gfx_paint(int x, int y, int c, int border)
{
    int sp, px, py, l, r, ny, i, inrun, dy, p;

    if (x < 0 || y < 0 || x >= GFX_W || y >= GFX_H)
        return 1;
    p = gfx_fb[y * GFX_W + x];
    if (p == border || p == c)
        return 1;
    sp = 0;
    gfx_stk[0] = x;
    gfx_stk[1] = y;
    sp = 1;
    while (sp > 0) {
        sp--;
        px = gfx_stk[sp * 2];
        py = gfx_stk[sp * 2 + 1];
        p = gfx_fb[py * GFX_W + px];
        if (p == border || p == c)
            continue;
        l = px;
        while (l > 0) {
            p = gfx_fb[py * GFX_W + l - 1];
            if (p == border || p == c)
                break;
            l--;
        }
        r = px;
        while (r < GFX_W - 1) {
            p = gfx_fb[py * GFX_W + r + 1];
            if (p == border || p == c)
                break;
            r++;
        }
        gfx_fill(l, py, r, py, c);
        for (dy = -1; dy <= 1; dy += 2) {
            ny = py + dy;
            if (ny < 0 || ny >= GFX_H)
                continue;
            inrun = 0;
            for (i = l; i <= r; i++) {
                p = gfx_fb[ny * GFX_W + i];
                if (p != border && p != c) {
                    if (!inrun) {
                        if (sp >= GFX_STACK)
                            return 0;
                        gfx_stk[sp * 2] = i;
                        gfx_stk[sp * 2 + 1] = ny;
                        sp++;
                        inrun = 1;
                    }
                } else
                    inrun = 0;
            }
        }
    }
    return 1;
}

/* ---- the palette -------------------------------------------------------------- */

/* Draw every pixel that holds attribute a again, in its colour now. */
static void gfx_repaint_attr(int a)
{
    int y, x, start, row;

    if (gfx_ymax[a] < gfx_ymin[a])
        return;
    for (y = gfx_ymin[a]; y <= gfx_ymax[a]; y++) {
        row = y * GFX_W;
        start = -1;
        for (x = 0; x <= GFX_W; x++) {
            if (x < GFX_W && gfx_fb[row + x] == a) {
                if (start < 0)
                    start = x;
            } else if (start >= 0) {
                gfx_gpu_rect(start, y, x - start, 1, a);
                start = -1;
            }
        }
    }
}

/* PALETTE attr, color: the attribute shows another colour, on everything
 * already drawn as well as what comes. */
static void gfx_palette(int attr, int ega)
{
    int a, old;

    if (!gfx_begin())
        return;
    old = gfx_rgb[attr];
    gfx_set_attr(attr, ega);
    if (gfx_rgb[attr] == old)
        return;
    gfx_text_colors();                  /* the paper may be this attribute */
    if (gfx_mode != 9) {
        os->term_redraw();              /* text mode: all text changes */
        return;
    }
    gfx_run_flush();
    if (attr == gfx_clean) {
        /* the whole background changes: clear, then put the rest back */
        clear_screen(gfx_rgb[attr]);
        for (a = 0; a < 16; a++)
            if (a != attr)
                gfx_repaint_attr(a);
        gfx_text_repaint();
    } else {
        gfx_repaint_attr(attr);
    }
}

/* ---- screen modes and colours ---------------------------------------------------- */

/* CLS: the whole screen to the background colour. */
static void gfx_cls(void)
{
    if (!gfx_begin())
        return;
    gfx_run_flush();
    if (gfx_mode == 9) {
        gfx_wipe(gfx_bg);
        clear_screen(gfx_rgb[gfx_bg]);
        gfx_text_blank();
    } else {
        clear_screen(gfx_rgb[gfx_bg]);
        /* the screen itself is clear now, so the terminal must not think the old text is still on it: a cell
         * whose new character equals its old one would never be drawn (GORILLA's name prompt lost the m and
         * u that "Your mission" had in the same cells). As in SCREEN 9: every cell empty, and drawn as such. */
        gfx_text_blank();
    }
}

/* SCREEN 0 (text) or SCREEN 9 (640x350 EGA): palette and colours back to
 * their defaults, and the screen cleared. 0 for any other mode. */
static int gfx_screen(int mode)
{
    if (mode != 0 && mode != 9)
        return 0;
    if (!gfx_begin())
        return 0;
    gfx_run_flush();
    gfx_mode = mode;
    gfx_default_palette();
    gfx_fg = (mode == 9) ? 15 : 7;
    gfx_bg = 0;
    gfx_wipe(0);
    gfx_text_colors();
    clear_screen(gfx_rgb[0]);
    gfx_text_blank();
    return 1;
}

/* COLOR fg, bg: the text colours, and the default for drawing statements.
 * A negative argument leaves that one alone. */
static void gfx_color(int fg, int bg)
{
    if (!gfx_begin())
        return;
    if (fg >= 0)
        gfx_fg = fg % 16;
    if (bg >= 0)
        gfx_bg = bg % 16;
    gfx_text_colors();
}

/* The program is over: the shell's colours back, and (when the program
 * used SCREEN) a clean screen. */
static void gfx_exit(void)
{
    int i;

    if (!gfx_ready)
        return;
    gfx_run_flush();
    for (i = 0; i < 16; i++)
        os->term_ink(i, gfx_term_pal[i]);
    os->term_paper_set(color_black);
    v32term_attr(0);
    if (gfx_mode != 0 || gfx_rgb[0] != color_black) {
        clear_screen(color_black);
        gfx_text_blank();
    }
    gfx_mode = 0;
    gfx_ready = 0;
    free(gfx_fb);
    gfx_fb = NULL;
    gfx_touched = 0;
    gfx_fg = 7;
    gfx_bg = 0;
}
