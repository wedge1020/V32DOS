/* ****************************************************************************
 *  modio.h -- printf and sprintf for a module that prints a lot (the commands
 *  that were once built into the cartridge). Include it after dosmod.h.
 *
 *  A module has no libc, so these are small copies of the two functions on top of
 *  os->putc and os->puts. They understand
 *
 *      %s  a string      %d  a number (plain, no thousands separators)
 *      %c  a character   %%  a percent sign
 *
 *  each with an optional field width and a - for left alignment: %-8s, %10d.
 *  sprintf has no limit on what it writes; make the buffer big enough.
 * ****************************************************************************/

#include <stdarg.h>

static char *fmt_dst;                   /* where the text goes: 0, the screen */

static void fmt_put(int c)
{
    if (fmt_dst != 0) {
        *fmt_dst = c;
        fmt_dst++;
        *fmt_dst = '\0';
    } else {
        os->putc(c);
    }
}

static void fmt_text(char *s, int width, int left)
{
    int n = slen(s), i;

    if (!left)
        for (i = n; i < width; i++)
            fmt_put(' ');
    for (i = 0; s[i] != '\0'; i++)
        fmt_put(s[i]);
    if (left)
        for (i = n; i < width; i++)
            fmt_put(' ');
}

static void fmt_run(char *fmt, va_list ap)
{
    int i, left, width, n, k, neg;
    char num[16];
    char one[2];

    for (i = 0; fmt[i] != '\0'; i++) {
        if (fmt[i] != '%') {
            fmt_put(fmt[i]);
            continue;
        }
        i++;
        left = 0;
        width = 0;
        if (fmt[i] == '-') {
            left = 1;
            i++;
        }
        while (fmt[i] >= '0' && fmt[i] <= '9') {
            width = width * 10 + fmt[i] - '0';
            i++;
        }
        if (fmt[i] == 's') {
            fmt_text(va_arg(ap, char *), width, left);
        } else if (fmt[i] == 'd') {
            n = va_arg(ap, int);
            k = 15;
            num[k] = '\0';
            neg = n < 0;
            if (neg)
                n = -n;
            if (n == 0) {
                k--;
                num[k] = '0';
            }
            while (n > 0) {
                k--;
                num[k] = '0' + n % 10;
                n /= 10;
            }
            if (neg) {
                k--;
                num[k] = '-';
            }
            fmt_text(num + k, width, left);
        } else if (fmt[i] == 'c') {
            one[0] = va_arg(ap, int);
            one[1] = '\0';
            fmt_text(one, width, left);
        } else if (fmt[i] == '%') {
            fmt_put('%');
        } else if (fmt[i] == '\0') {
            break;
        }
    }
}

static void printf(char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    fmt_dst = 0;
    fmt_run(fmt, ap);
    va_end(ap);
}

static void sprintf(char *dst, char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    dst[0] = '\0';
    fmt_dst = dst;
    fmt_run(fmt, ap);
    fmt_dst = 0;
    va_end(ap);
}
