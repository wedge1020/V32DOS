/* ****************************************************************************
 *  v32dos-edit.c -- the V32DOS screen editor (V32DOS 1.1).
 *
 *  A full-screen text editor (EDLIN's replacement): arrows move, F1 saves,
 *  ESC opens the save/quit menu, everything else types. The file lives
 *  whole in ed_text while it is open; saving writes it to the file's
 *  drive through V32DOS's own file layer (dos_fopen/dos_fputc/dos_fclose,
 *  so paths like B:\NOTES\MINE.TXT work, and parent directories are
 *  created as needed).
 *
 *  This file is #included by v32dos.c: it needs the configuration
 *  defines (DOS_LINE_MAX, ED_MAX, ED_ROWS, the DOS_ERR_* codes), the
 *  string helpers and the file layer of v32dos-fs.c.
 * ****************************************************************************/

static int ed_text[ED_MAX];
static int ed_len;
static int ed_cur;
static int ed_top;                  /* first displayed line */
static int ed_dirty;
static char ed_name[DOS_LINE_MAX];
static char ed_note[44];            /* one-line status message */

static int ed_cur_line(void)
{
    int i, n = 0;

    for (i = 0; i < ed_cur; i++)
        if (ed_text[i] == '\n')
            n++;
    return n;
}

static int ed_line_start(int line)
{
    int i, n = 0;

    if (line <= 0)
        return 0;
    for (i = 0; i < ed_len; i++) {
        if (ed_text[i] == '\n') {
            n++;
            if (n == line)
                return i + 1;
        }
    }
    return ed_len;
}

static int ed_line_len(int ls)
{
    int n = 0;

    while (ls + n < ed_len && ed_text[ls + n] != '\n')
        n++;
    return n;
}

static void ed_move_up(void)
{
    int line, col, ls;

    line = ed_cur_line();
    if (line == 0) {
        ed_cur = 0;
        return;
    }
    ls = ed_line_start(line);
    col = ed_cur - ls;
    ls = ed_line_start(line - 1);
    if (col > ed_line_len(ls))
        col = ed_line_len(ls);
    ed_cur = ls + col;
}

static void ed_move_down(void)
{
    int line, col, ls;

    line = ed_cur_line();
    ls = ed_line_start(line);
    col = ed_cur - ls;
    ls = ed_line_start(line + 1);
    if (ls >= ed_len) {
        ed_cur = ed_len;                    /* no next line: to the end */
        return;
    }
    if (col > ed_line_len(ls))
        col = ed_line_len(ls);
    ed_cur = ls + col;
}

static int ed_insert(int c)
{
    int i;

    if (ed_len >= ED_MAX)
        return 0;
    for (i = ed_len; i > ed_cur; i--)
        ed_text[i] = ed_text[i - 1];
    ed_text[ed_cur] = c;
    ed_cur++;
    ed_len++;
    ed_dirty = 1;
    return 1;
}

static void ed_delete_at(int at)
{
    int i;

    if (at < 0 || at >= ed_len)
        return;
    for (i = at; i < ed_len - 1; i++)
        ed_text[i] = ed_text[i + 1];
    ed_len--;
    ed_dirty = 1;
}

static int ed_save(void)
{
    int h, i;

    h = dos_fopen(ed_name, 1);
    if (h < 0)
        return 0;
    for (i = 0; i < ed_len; i++)
        if (dos_fputc(h, ed_text[i]) < 0) {
            dos_fclose(h);
            return 0;
        }
    if (dos_fclose(h) < 0)
        return 0;
    ed_dirty = 0;
    return 1;
}

static void ed_render(void)
{
    char bar[128];
    char num[24];
    int line, ls, crow, ccol, vrow, vcol, i, row, col, c;

    line = ed_cur_line();
    if (line < ed_top)
        ed_top = line;
    if (line > ed_top + ED_ROWS - 1)
        ed_top = line - (ED_ROWS - 1);

    v32term_attr(0);
    v32term_fill(0, 0, ED_ROWS, V32TERM_COLS, ' ');

    i = ed_line_start(ed_top);
    row = 0;
    col = 0;
    while (row < ED_ROWS && i < ed_len) {
        c = ed_text[i];
        if (c == '\n') {
            row++;
            col = 0;
        } else {
            if (col >= V32TERM_COLS) {
                row++;
                col = 0;
            }
            if (row < ED_ROWS)
                v32term_set(row, col, c);
            col++;
        }
        i++;
    }

    /* the cursor: reverse video on the cell it sits on */
    ls = ed_line_start(line);
    ccol = ed_cur - ls;
    crow = line - ed_top;
    vrow = crow + ccol / V32TERM_COLS;
    vcol = ccol % V32TERM_COLS;
    if (vrow >= 0 && vrow < ED_ROWS) {
        if (ed_cur < ed_len)
            c = ed_text[ed_cur];
        else
            c = ' ';
        v32term_set(vrow, vcol, c | V32TERM_REVERSE);
    }

    /* the status bar */
    bar[0] = '\0';
    sappend(bar, "F1=Save  ESC=Menu  ");
    sappend(bar, ed_name);
    sappend(bar, "  Ln ");
    sprintf(num, "%d", line + 1);
    sappend(bar, num);
    sappend(bar, " Col ");
    sprintf(num, "%d", ccol + 1);
    sappend(bar, num);
    sprintf(num, " %d/%d words", ed_len, ED_MAX);
    sappend(bar, num);
    if (ed_dirty)
        sappend(bar, " *");
    if (ed_note[0] != '\0') {
        sappend(bar, "  |  ");
        sappend(bar, ed_note);
    }
    bar[79] = '\0';
    v32term_fill(23, 0, 1, V32TERM_COLS, ' ' | V32TERM_REVERSE);
    v32term_text(23, 0, bar, V32TERM_REVERSE);
    v32term_flush();
}

/* 0 = keep editing, 1 = save and exit, 2 = exit without saving. */
static int ed_menu(void)
{
    int c;

    v32term_fill(23, 0, 1, V32TERM_COLS, ' ' | V32TERM_REVERSE);
    v32term_text(23, 0,
        "S=Save and exit  Q=Exit without saving  ESC=Keep editing",
        V32TERM_REVERSE);
    v32term_flush();
    for (;;) {
        c = dos_raw_key();
        if (c == 's' || c == 'S')
            return 1;
        if (c == 'q' || c == 'Q')
            return 2;
        if (c == 27)
            return 0;
    }
}

/* 1 = discard the changes, 0 = keep editing. */
static int ed_confirm_discard(void)
{
    int c;

    v32term_fill(23, 0, 1, V32TERM_COLS, ' ' | V32TERM_REVERSE);
    v32term_text(23, 0, "Changes not saved. Discard them? (Y/N)",
                 V32TERM_REVERSE);
    v32term_flush();
    for (;;) {
        c = dos_raw_key();
        if (c == 'y' || c == 'Y')
            return 1;
        if (c == 'n' || c == 'N' || c == 27)
            return 0;
    }
}

static void cmd_edit(char *name)
{
    int h, c, k, m, truncated, run;

    if (name[0] == '\0') {
        printf("File name required:  EDIT filename\n");
        return;
    }
    scopy(ed_name, name);
    ed_len = 0;
    ed_cur = 0;
    ed_top = 0;
    ed_dirty = 0;
    ed_note[0] = '\0';
    truncated = 0;

    h = dos_fopen(ed_name, 0);
    if (h >= 0) {
        while (ed_len < ED_MAX) {
            c = dos_fgetc(h);
            if (c < 0)
                break;
            c &= 255;
            if (c == 13)
                continue;                   /* carriage returns */
            if (c == 10)
                c = '\n';
            ed_text[ed_len] = c;
            ed_len++;
        }
        if (ed_len == ED_MAX) {
            c = dos_fgetc(h);
            if (c >= 0)
                truncated = 1;
        }
        dos_fclose(h);
    } else if (dos_errno != DOS_ERR_NOTFOUND) {
        /* not "simply absent": no card, a foreign card, it is a
         * directory... refuse to start the editor */
        printf("%s\n", dos_errmsg());
        return;
    }
    if (truncated)
        scopy(ed_note, "FILE TRUNCATED");

    run = 1;
    while (run) {
        ed_render();
        ed_note[0] = '\0';
        k = dos_raw_key();
        if (k == 1)
            ed_move_up();
        else if (k == 2)
            ed_move_down();
        else if (k == 3) {
            if (ed_cur > 0)
                ed_cur--;
        } else if (k == 4) {
            if (ed_cur < ed_len)
                ed_cur++;
        } else if (k == 13 || k == 10)
            ed_insert('\n');
        else if (k == 8) {                  /* backspace */
            if (ed_cur > 0) {
                ed_cur--;
                ed_delete_at(ed_cur);
            }
        } else if (k == 127)
            ed_delete_at(ed_cur);           /* delete */
        else if (k == 9) {                  /* tab: four spaces */
            ed_insert(' ');
            ed_insert(' ');
            ed_insert(' ');
            ed_insert(' ');
        } else if (k == 14) {               /* F1: save */
            if (!ed_save())
                scopy(ed_note, "SAVE FAILED");
        } else if (k == 27) {               /* escape: the menu */
            m = ed_menu();
            if (m == 1) {
                if (ed_save())
                    run = 0;
                else
                    scopy(ed_note, "SAVE FAILED");
            } else if (m == 2) {
                if (!ed_dirty)
                    run = 0;
                else if (ed_confirm_discard() == 1)
                    run = 0;
            }
        } else if (k >= 32 && k < 127) {
            if (!ed_insert(k))
                scopy(ed_note, "BUFFER FULL");
        }
    }
    v32term_attr(0);
    v32term_clear();
    v32term_redraw();
    v32term_goto(0, 0);
}
