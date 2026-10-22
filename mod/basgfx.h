/* ****************************************************************************
 *  mod/basgfx.h -- BASIC's graphics, sound and colour statements
 *
 *  Included by basic.c, after its expression parser and before the
 *  statement dispatcher, so it can use bas_expr() and friends. The drawing
 *  itself is gfx.h's; this file reads the statements' arguments:
 *
 *    SCREEN mode                   0 text, 9 graphics (640x350, 16 of 64 colours)
 *    COLOR [fg][, bg]              text colours; fg is also the drawing default
 *    PALETTE [attr, ega]           attribute -> one of 64 EGA colours (none: reset)
 *    PSET (x, y)[, c]
 *    LINE (x1, y1)-(x2, y2)[, c[, B | BF]]
 *    CIRCLE (x, y), r[, c[, start[, end[, aspect]]]]     radians; empty args allowed
 *    PAINT (x, y)[, c[, border]]
 *    GET (x1, y1)-(x2, y2), array  save a rectangle in a numeric array
 *    PUT (x, y), array[, PSET | XOR | OR | AND]          XOR is the default
 *    PLAY "music"                  accepted, and silent for now
 *    POINT(x, y)                   a function: the attribute there, -1 off screen
 *
 *  A GET picture is the array's first two elements (width, height) and then
 *  one element per pixel, row by row, each holding the pixel's attribute.
 *  The array must be DIMmed for at least width * height + 2 elements.
 * ****************************************************************************/

/* the next argument as a number */
static float bas_gnum(int *tp)
{
    struct bas_val v;

    bas_val_init(&v);
    bas_expr(tp, &v);
    if (bas_errmsg)
        return 0;
    if (!bas_isnum(&v)) {
        bas_error("Type mismatch");
        bas_val_free(&v);
        return 0;
    }
    return v.f;
}

/* "(x, y)", rounded to whole pixels */
static int bas_gpoint(int *tp, int *x, int *y)
{
    float a, b;

    if (!bas_expect(tp, '('))
        return 0;
    a = bas_gnum(tp);
    if (bas_errmsg)
        return 0;
    if (!bas_expect(tp, ','))
        return 0;
    b = bas_gnum(tp);
    if (bas_errmsg)
        return 0;
    if (!bas_expect(tp, ')'))
        return 0;
    *x = bas_round(a);
    *y = bas_round(b);
    return 1;
}

/* a colour attribute argument, 0..15 */
static int bas_gattr(int *tp, int *out)
{
    int c;

    c = bas_round(bas_gnum(tp));
    if (bas_errmsg)
        return 0;
    if (c < 0 || c > 15) {
        bas_error("Illegal function call");
        return 0;
    }
    *out = c;
    return 1;
}

/* an argument left empty: the next token is a comma or the end of the
 * statement */
static int bas_gempty(int *tp)
{
    return bas_tok_isop(*tp, ',') || *tp >= bas_ntoks ||
           bas_toks[*tp].kind == TK_EOL || bas_tok_isop(*tp, ':');
}

/* POINT(x, y), from the expression parser. */
static void bas_gpointfn(int *tp, struct bas_val *out)
{
    int x, y;

    if (!bas_gpoint(tp, &x, &y))
        return;
    out->type = BT_INT;
    out->f = gfx_point(x, y);
}

/* The array named at *tp, for GET and PUT. */
static struct basic_var *bas_garray(int *tp)
{
    struct basic_var *av;

    if (bas_toks[*tp].kind != TK_ID) {
        bas_error("Array name expected");
        return NULL;
    }
    av = bas_var_find(bas_toks[*tp].name);
    (*tp)++;
    if (av == NULL || !av->is_array || av->type == BT_STR) {
        bas_error("GET and PUT need a numeric array");
        return NULL;
    }
    return av;
}

static int bas_st_gfx(int *tp, int k)
{
    int x1, y1, x2, y2, c, flag, i, border, arc, mode;
    float r, a0, a1, asp, v;
    struct bas_val sv;
    struct basic_var *av;

    (*tp)++;
    switch (k) {
    case KW_SCREEN:
        c = bas_round(bas_gnum(tp));
        if (bas_errmsg)
            return BR_ERR;
        while (bas_tok_isop(*tp, ',')) {        /* colour switch, pages: ignored */
            (*tp)++;
            if (!bas_gempty(tp))
                bas_gnum(tp);
            if (bas_errmsg)
                return BR_ERR;
        }
        if (!gfx_screen(c)) {
            bas_error("Illegal function call");
            return BR_ERR;
        }
        bas_row = 0;
        bas_col = 0;
        return BR_CONT;

    case KW_COLOR:
        x1 = -1;
        y1 = -1;
        if (!bas_gempty(tp) || bas_tok_isop(*tp, ',')) {
            if (!bas_tok_isop(*tp, ',') && !bas_gempty(tp)) {
                if (!bas_gattr(tp, &x1))
                    return BR_ERR;
            }
            if (bas_tok_isop(*tp, ',')) {
                (*tp)++;
                if (!bas_gempty(tp))
                    if (!bas_gattr(tp, &y1))
                        return BR_ERR;
            }
        }
        gfx_color(x1, y1);
        return BR_CONT;

    case KW_PALETTE:
        if (bas_gempty(tp)) {                   /* PALETTE alone: the defaults */
            for (i = 0; i < 16; i++)
                gfx_palette(i, gfx_defpal[i]);
            return BR_CONT;
        }
        if (!bas_gattr(tp, &x1))
            return BR_ERR;
        if (!bas_expect(tp, ','))
            return BR_ERR;
        c = bas_round(bas_gnum(tp));
        if (bas_errmsg)
            return BR_ERR;
        if (c < 0 || c > 63) {
            bas_error("Illegal function call");
            return BR_ERR;
        }
        gfx_palette(x1, c);
        return BR_CONT;

    case KW_PSET:
        if (!bas_gpoint(tp, &x1, &y1))
            return BR_ERR;
        if (!gfx_begin()) {
            bas_error("Out of memory");
            return BR_ERR;
        }
        c = gfx_fg;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            if (!bas_gempty(tp))
                if (!bas_gattr(tp, &c))
                    return BR_ERR;
        }
        gfx_pset(x1, y1, c);
        return BR_CONT;

    case KW_LINE:
        if (!bas_gpoint(tp, &x1, &y1))
            return BR_ERR;
        if (!bas_expect(tp, '-'))
            return BR_ERR;
        if (!bas_gpoint(tp, &x2, &y2))
            return BR_ERR;
        if (!gfx_begin()) {
            bas_error("Out of memory");
            return BR_ERR;
        }
        c = gfx_fg;
        flag = 0;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            if (!bas_gempty(tp))
                if (!bas_gattr(tp, &c))
                    return BR_ERR;
            if (bas_tok_isop(*tp, ',')) {
                (*tp)++;
                if (bas_toks[*tp].kind != TK_ID) {
                    bas_error("B or BF expected");
                    return BR_ERR;
                }
                if (streq(bas_toks[*tp].name, "B"))
                    flag = 1;
                else if (streq(bas_toks[*tp].name, "BF"))
                    flag = 2;
                else {
                    bas_error("B or BF expected");
                    return BR_ERR;
                }
                (*tp)++;
            }
        }
        if (flag == 0)
            gfx_line(x1, y1, x2, y2, c);
        else if (flag == 1)
            gfx_box(x1, y1, x2, y2, c);
        else
            gfx_fill(x1, y1, x2, y2, c);
        return BR_CONT;

    case KW_CIRCLE:
        if (!bas_gpoint(tp, &x1, &y1))
            return BR_ERR;
        if (!bas_expect(tp, ','))
            return BR_ERR;
        r = bas_gnum(tp);
        if (bas_errmsg)
            return BR_ERR;
        if (!gfx_begin()) {
            bas_error("Out of memory");
            return BR_ERR;
        }
        c = gfx_fg;
        arc = 0;
        a0 = 0;
        a1 = 6.2831853;
        asp = GFX_ASPECT;
        for (i = 0; i < 4; i++) {
            if (!bas_tok_isop(*tp, ','))
                break;
            (*tp)++;
            if (bas_gempty(tp))
                continue;
            if (i == 0) {
                if (!bas_gattr(tp, &c))
                    return BR_ERR;
                continue;
            }
            v = bas_gnum(tp);
            if (bas_errmsg)
                return BR_ERR;
            if (i == 1) {
                a0 = v;
                arc = 1;
            } else if (i == 2) {
                a1 = v;
                arc = 1;
            } else
                asp = v;
        }
        if (r < 0 || (arc && (a0 < 0 || a1 < 0))) {
            bas_error("Illegal function call");
            return BR_ERR;
        }
        gfx_circle(x1, y1, r, c, a0, a1, arc, asp);
        return BR_CONT;

    case KW_PAINT:
        if (!bas_gpoint(tp, &x1, &y1))
            return BR_ERR;
        if (!gfx_begin()) {
            bas_error("Out of memory");
            return BR_ERR;
        }
        c = gfx_fg;
        border = -2;
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            if (!bas_gempty(tp))
                if (!bas_gattr(tp, &c))
                    return BR_ERR;
            if (bas_tok_isop(*tp, ',')) {
                (*tp)++;
                if (!bas_gattr(tp, &border))
                    return BR_ERR;
            }
        }
        if (border == -2)
            border = c;
        if (!gfx_paint(x1, y1, c, border)) {
            bas_error("PAINT area too complex");
            return BR_ERR;
        }
        return BR_CONT;

    case KW_GET:
        if (!bas_gpoint(tp, &x1, &y1))
            return BR_ERR;
        if (!bas_expect(tp, '-'))
            return BR_ERR;
        if (!bas_gpoint(tp, &x2, &y2))
            return BR_ERR;
        if (!bas_expect(tp, ','))
            return BR_ERR;
        av = bas_garray(tp);
        if (av == NULL)
            return BR_ERR;
        {
            int xa, xb, ya, yb, w, h, n, p, xx, yy, pv;

            xa = x1 < x2 ? x1 : x2;
            xb = x1 < x2 ? x2 : x1;
            ya = y1 < y2 ? y1 : y2;
            yb = y1 < y2 ? y2 : y1;
            w = xb - xa + 1;
            h = yb - ya + 1;
            n = av->hi - av->lo + 1;
            if (w * h + 2 > n) {
                bas_error("GET array too small");
                return BR_ERR;
            }
            av->fa[0] = w;
            av->fa[1] = h;
            p = 2;
            for (yy = ya; yy <= yb; yy++)
                for (xx = xa; xx <= xb; xx++) {
                    pv = gfx_point(xx, yy);
                    av->fa[p] = pv < 0 ? 0 : pv;
                    p++;
                }
        }
        return BR_CONT;

    case KW_PUT:
        if (!bas_gpoint(tp, &x1, &y1))
            return BR_ERR;
        if (!bas_expect(tp, ','))
            return BR_ERR;
        av = bas_garray(tp);
        if (av == NULL)
            return BR_ERR;
        mode = 2;                               /* XOR is PUT's default */
        if (bas_tok_isop(*tp, ',')) {
            (*tp)++;
            if (bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_PSET)
                mode = 0;
            else if (bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_OR)
                mode = 1;
            else if (bas_toks[*tp].kind == TK_KW && bas_toks[*tp].ival == KW_AND)
                mode = 3;
            else if (bas_toks[*tp].kind == TK_ID && streq(bas_toks[*tp].name, "XOR"))
                mode = 2;
            else {
                bas_error("PUT action expected");
                return BR_ERR;
            }
            (*tp)++;
        }
        {
            int w, h, xx, yy, p, dst, s, out;

            w = (int)av->fa[0];
            h = (int)av->fa[1];
            if (w <= 0 || h <= 0 || w * h + 2 > av->hi - av->lo + 1) {
                bas_error("PUT of an empty picture");
                return BR_ERR;
            }
            if (!gfx_begin()) {
            bas_error("Out of memory");
            return BR_ERR;
        }
            p = 2;
            for (yy = 0; yy < h; yy++)
                for (xx = 0; xx < w; xx++) {
                    s = (int)av->fa[p] & 15;
                    p++;
                    dst = gfx_point(x1 + xx, y1 + yy);
                    if (dst < 0) {
                        gfx_run_flush();
                        continue;
                    }
                    if (mode == 0)
                        out = s;
                    else if (mode == 1)
                        out = dst | s;
                    else if (mode == 3)
                        out = dst & s;
                    else
                        out = dst ^ s;
                    gfx_plot(x1 + xx, y1 + yy, out);
                }
            gfx_run_flush();
        }
        return BR_CONT;

    case KW_PLAY:
        bas_val_init(&sv);
        bas_expr(tp, &sv);
        if (bas_errmsg)
            return BR_ERR;
        if (sv.type != BT_STR) {
            bas_error("Type mismatch");
            bas_val_free(&sv);
            return BR_ERR;
        }
        c = snd_play(sv.s);
        bas_val_free(&sv);
        if (c) {
            bas_error("Illegal function call");
            return BR_ERR;
        }
        return BR_CONT;

    case KW_SOUND:
        r = bas_gnum(tp);               /* frequency in Hz */
        if (bas_errmsg)
            return BR_ERR;
        if (!bas_tok_isop(*tp, ',')) {
            bas_error("Syntax error");
            return BR_ERR;
        }
        (*tp)++;
        a0 = bas_gnum(tp);              /* duration in clock ticks */
        if (bas_errmsg)
            return BR_ERR;
        if (r < 37 || r > 32767 || a0 < 0 || a0 > 65535) {
            bas_error("Illegal function call");
            return BR_ERR;
        }
        snd_tone(r, a0);
        return BR_CONT;

    case KW_BEEP:
        snd_tone(800, 4.55);            /* a quarter of a second */
        return BR_CONT;
    }
    bas_error("Syntax error");
    return BR_ERR;
}
