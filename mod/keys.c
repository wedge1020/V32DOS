/* ****************************************************************************
 *  keys.c -- KEYS.COM, a loadable PROGRAM: shows what the keyboard sends.
 *
 *  Type keys and see their codes; F1 reads a line with os->getline, ESC
 *  ends. It is also the example of the version 5 API: getkey / keyhit /
 *  getline, the terminal calls, frame and ticks.
 *
 *  Build:  v32mod -p -o KEYS.COM mod/keys.c         (mod/build.sh does)
 * ****************************************************************************/

#include "dosmod.h"

static void bar(int row, char *text)
{
    os->term_fill(row, 0, 1, DOS_COLS, ' ' | DOS_ATTR_REVERSE);
    os->term_text(row, 1, text, DOS_ATTR_REVERSE);
}

static void show(int row, char *label, int n)
{
    char line[40];

    os->term_fill(row, 0, 1, DOS_COLS, ' ');
    scopy(line, label);
    os->term_text(row, 2, line, 0);
    os->term_goto(row, 2 + slen(label));
    os->putd(n);
}

void main(void)
{
    int key, waited, shown = 0, t0;
    char buf[32];

    os->cls();
    bar(0, "KEYS: press keys (ESC ends, F1 reads a line, any key stops the wait)");
    os->term_text(2, 2, "last key code:", 0);
    show(4, "keys seen: ", 0);

    t0 = os->ticks();
    for (;;) {
        /* keyhit never waits: count frames until a key arrives */
        waited = 0;
        while ((key = os->keyhit()) < 0) {
            os->frame();
            waited++;
        }
        shown++;
        if (key == DOS_KEY_ESC)
            break;
        show(2, "last key code: ", key);
        show(4, "keys seen: ", shown);
        show(5, "frames waited: ", waited);
        if (key >= 32 && key < 127) {
            buf[0] = key;
            buf[1] = '\0';
            os->term_fill(6, 0, 1, DOS_COLS, ' ');
            os->term_text(6, 2, "character: ", 0);
            os->term_text(6, 13, buf, DOS_INK(2));
        }
        if (key == DOS_KEY_F1) {
            os->term_goto(8, 2);
            os->puts("line> ");
            os->getline(buf, sizeof(buf));
            os->term_goto(9, 2);
            os->puts("you typed [");
            os->puts(buf);
            os->puts("]");
        }
    }
    os->term_goto(DOS_ROWS - 2, 0);
    os->puts("KEYS ended after ");
    os->putd((os->ticks() - t0) / 60);
    os->puts(" seconds.\n");
}
