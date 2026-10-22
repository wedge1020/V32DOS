/* ****************************************************************************
 *  edit.c -- EDIT: the V32DOS screen editor, as a loadable PROGRAM
 *  (C:\DOS\EDIT.COM). Needs API version 10.
 *
 *    EDIT filename
 *
 *  A full-screen text editor (EDLIN's replacement): arrows move, F1 saves,
 *  ESC opens the save/quit menu, everything else types. The file lives whole
 *  in memory while it is open (ED_MAX words: a buffer taken from the heap);
 *  saving writes it to the file's drive through V32DOS's own file layer, so
 *  paths like B:\NOTES\MINE.TXT work, and parent directories are created as
 *  needed.
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"

#define ED_MAX             16384   /* editor buffer, in words */
#define ED_ROWS            23      /* editor text rows (24th is the bar) */

static int *ed_text;                /* the buffer: ED_MAX words */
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

    h = os->fopen(ed_name, 1);
    if (h < 0)
        return 0;
    for (i = 0; i < ed_len; i++)
        if (os->fputc(h, ed_text[i]) < 0) {
            os->fclose(h);
            return 0;
        }
    if (os->fclose(h) < 0)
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

    os->term_attr(0);
    os->term_fill(0, 0, ED_ROWS, DOS_COLS, ' ');

    i = ed_line_start(ed_top);
    row = 0;
    col = 0;
    while (row < ED_ROWS && i < ed_len) {
        c = ed_text[i];
        if (c == '\n') {
            row++;
            col = 0;
        } else {
            if (col >= DOS_COLS) {
                row++;
                col = 0;
            }
            if (row < ED_ROWS)
                os->term_set(row, col, c);
            col++;
        }
        i++;
    }

    /* the cursor: reverse video on the cell it sits on */
    ls = ed_line_start(line);
    ccol = ed_cur - ls;
    crow = line - ed_top;
    vrow = crow + ccol / DOS_COLS;
    vcol = ccol % DOS_COLS;
    if (vrow >= 0 && vrow < ED_ROWS) {
        if (ed_cur < ed_len)
            c = ed_text[ed_cur];
        else
            c = ' ';
        os->term_set(vrow, vcol, c | DOS_ATTR_REVERSE);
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
    os->term_fill(23, 0, 1, DOS_COLS, ' ' | DOS_ATTR_REVERSE);
    os->term_text(23, 0, bar, DOS_ATTR_REVERSE);
    os->flush();
}

/* 0 = keep editing, 1 = save and exit, 2 = exit without saving. */
static int ed_menu(void)
{
    int c;

    os->term_fill(23, 0, 1, DOS_COLS, ' ' | DOS_ATTR_REVERSE);
    os->term_text(23, 0,
        "S=Save and exit  Q=Exit without saving  ESC=Keep editing",
        DOS_ATTR_REVERSE);
    os->flush();
    for (;;) {
        c = os->getkey();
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

    os->term_fill(23, 0, 1, DOS_COLS, ' ' | DOS_ATTR_REVERSE);
    os->term_text(23, 0, "Changes not saved. Discard them? (Y/N)",
                 DOS_ATTR_REVERSE);
    os->flush();
    for (;;) {
        c = os->getkey();
        if (c == 'y' || c == 'Y')
            return 1;
        if (c == 'n' || c == 'N' || c == 27)
            return 0;
    }
}

void main(void)
{
    char *name = os->args;
    int h, c, k, m, truncated, run;

    if (name[0] == '\0') {
        printf("File name required:  EDIT filename\n");
        os->set_errorlevel(1);
        return;
    }
    ed_text = (int *)os->malloc(ED_MAX);
    if (ed_text == 0) {
        printf("Not enough memory for the editor\n");
        os->set_errorlevel(1);
        return;
    }
    scopy(ed_name, name);
    ed_len = 0;
    ed_cur = 0;
    ed_top = 0;
    ed_dirty = 0;
    ed_note[0] = '\0';
    truncated = 0;

    h = os->fopen(ed_name, 0);
    if (h >= 0) {
        while (ed_len < ED_MAX) {
            c = os->fgetc(h);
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
            c = os->fgetc(h);
            if (c >= 0)
                truncated = 1;
        }
        os->fclose(h);
    } else if (os->last_error() != DOS_ERR_NOTFOUND) {
        /* not "simply absent": no card, a foreign card, it is a
         * directory... refuse to start the editor */
        os->print_error();
        os->free(ed_text);
        return;
    }
    if (truncated)
        scopy(ed_note, "FILE TRUNCATED");

    run = 1;
    while (run) {
        ed_render();
        ed_note[0] = '\0';
        k = os->getkey();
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
    os->free(ed_text);
    os->term_attr(0);
    os->cls();
    os->term_goto(0, 0);
}
