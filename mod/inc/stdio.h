/* stdio.h -- a part of the C library for a program built with CC (C:\INC\STDIO.H), header only: printf and friends, character
 * and line input, files through the system's own (os->fopen: whole files, read OR write, no append, no seeking).
 *   printf family: %d %i %u %x %X %o %c %s %p %% with the flags - 0 + space #, a width and a precision (also *), and the
 *   length letters l, h (all one word here). No %f/%e/%g (floating point is not printed). Output goes to os->putc, so it
 *   follows `>` and `|`. stdout and stderr are the screen; stdin is the keyboard (getchar, fgets), or the redirected file.
 * Not here: scanf, fseek/ftell, tmpfile, setvbuf. The program ends by returning from main(). */
#ifndef _V32DOS_STDIO_H
#define _V32DOS_STDIO_H
#include <stdarg.h>
#include <stddef.h>
#include "dosmod.h"

#define EOF (-1)
#define BUFSIZ 256
typedef struct _v32_file { int h; int mode; int eof; int err; int unget; } FILE;   /* mode: 0 read, 1 write, 2 screen, 3 keyboard */
static FILE _v32_stdin = { -1, 3, 0, 0, -2 }, _v32_stdout = { -1, 2, 0, 0, -2 };
#define stdin  (&_v32_stdin)
#define stdout (&_v32_stdout)
#define stderr (&_v32_stdout)

/* the formatter writes through a sink: a buffer (snprintf: n counts every character, only cap-1 are stored) or a stream */
struct _v32_sink { char *buf; int cap; int n; FILE *f; };

static void _v32_emit(struct _v32_sink *k, int c)
{
    if (k->buf) {
        if (k->n + 1 < k->cap) k->buf[k->n] = (char)c;
    } else if (k->f->mode == 1) {
        if (os->fputc(k->f->h, c) < 0) k->f->err = 1;
    } else {
        os->putc(c);
    }
    k->n++;
}

static void _v32_pad(struct _v32_sink *k, int c, int n)
{
    while (n-- > 0) _v32_emit(k, c);
}

/* one number: digits of the magnitude in `base`, with sign / prefix, padded to `width` */
static void _v32_num(struct _v32_sink *k, unsigned int v, int neg, int base, int upper, int width, int prec, int left, int zero, int plus, int space, int alt)
{
    char tmp[34];
    int n = 0, len, lead = 0, z, sign = 0;
    const char *dig = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (v == 0 && prec == 0) n = 0;
    else do { tmp[n++] = dig[v % (unsigned)base]; v /= (unsigned)base; } while (v);
    if (neg) sign = '-'; else if (plus) sign = '+'; else if (space) sign = ' ';
    if (alt && base == 16 && n) lead = 2;
    else if (alt && base == 8 && (n == 0 || tmp[n - 1] != '0')) { tmp[n++] = '0'; }
    z = prec > n ? prec - n : 0;
    len = n + z + lead + (sign ? 1 : 0);
    if (prec >= 0) zero = 0;
    if (!left && !zero) _v32_pad(k, ' ', width - len);
    if (sign) _v32_emit(k, sign);
    if (lead) { _v32_emit(k, '0'); _v32_emit(k, upper ? 'X' : 'x'); }
    if (!left && zero) _v32_pad(k, '0', width - len);
    _v32_pad(k, '0', z);
    while (n) _v32_emit(k, tmp[--n]);
    if (left) _v32_pad(k, ' ', width - len);
}

static int _v32_format(struct _v32_sink *k, const char *fmt, va_list ap)
{
    int c, left, zero, plus, space, alt, width, prec, v, len, i;
    unsigned int u;
    const char *s;
    for (; (c = *fmt) != 0; fmt++) {
        if (c != '%') { _v32_emit(k, c); continue; }
        fmt++;
        left = zero = plus = space = alt = 0;
        for (;; fmt++) {
            if (*fmt == '-') left = 1; else if (*fmt == '0') zero = 1; else if (*fmt == '+') plus = 1;
            else if (*fmt == ' ') space = 1; else if (*fmt == '#') alt = 1; else break;
        }
        width = 0; prec = -1;
        if (*fmt == '*') { width = va_arg(ap, int); fmt++; if (width < 0) { left = 1; width = -width; } }
        else while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') {
            fmt++; prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            else while (*fmt >= '0' && *fmt <= '9') prec = prec * 10 + (*fmt++ - '0');
        }
        while (*fmt == 'l' || *fmt == 'h' || *fmt == 'z' || *fmt == 't') fmt++;
        switch (*fmt) {
        case 'd': case 'i':
            v = va_arg(ap, int);
            _v32_num(k, v < 0 ? 0u - (unsigned)v : (unsigned)v, v < 0, 10, 0, width, prec, left, zero, plus, space, 0);
            break;
        case 'u': u = va_arg(ap, unsigned int); _v32_num(k, u, 0, 10, 0, width, prec, left, zero, 0, 0, 0); break;
        case 'x': u = va_arg(ap, unsigned int); _v32_num(k, u, 0, 16, 0, width, prec, left, zero, 0, 0, alt); break;
        case 'X': u = va_arg(ap, unsigned int); _v32_num(k, u, 0, 16, 1, width, prec, left, zero, 0, 0, alt); break;
        case 'o': u = va_arg(ap, unsigned int); _v32_num(k, u, 0, 8, 0, width, prec, left, zero, 0, 0, alt); break;
        case 'p': u = va_arg(ap, unsigned int); _v32_num(k, u, 0, 16, 0, width, prec, left, zero, 0, 0, 1); break;
        case 'c':
            v = va_arg(ap, int);
            if (!left) _v32_pad(k, ' ', width - 1);
            _v32_emit(k, v);
            if (left) _v32_pad(k, ' ', width - 1);
            break;
        case 's':
            s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            for (len = 0; s[len] && (prec < 0 || len < prec); len++) ;
            if (!left) _v32_pad(k, ' ', width - len);
            for (i = 0; i < len; i++) _v32_emit(k, s[i]);
            if (left) _v32_pad(k, ' ', width - len);
            break;
        case '%': _v32_emit(k, '%'); break;
        case 0: return k->n;
        default: _v32_emit(k, '%'); _v32_emit(k, *fmt); break;      /* %f and the like: shown as they were written */
        }
    }
    return k->n;
}

static int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap)
{
    struct _v32_sink k;
    int n;
    k.buf = buf; k.cap = (int)cap; k.n = 0; k.f = 0;
    n = _v32_format(&k, fmt, ap);
    if (cap > 0) buf[n < (int)cap ? n : (int)cap - 1] = 0;
    return n;
}
static int vsprintf(char *buf, const char *fmt, va_list ap) { return vsnprintf(buf, 0x7FFFFFFF, fmt, ap); }
static int vfprintf(FILE *f, const char *fmt, va_list ap)
{
    struct _v32_sink k;
    k.buf = 0; k.cap = 0; k.n = 0; k.f = f;
    return _v32_format(&k, fmt, ap);
}
static int vprintf(const char *fmt, va_list ap) { return vfprintf(stdout, fmt, ap); }
static int printf(const char *fmt, ...)
{
    va_list ap; int n;
    va_start(ap, fmt); n = vfprintf(stdout, fmt, ap); va_end(ap);
    return n;
}
static int fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap; int n;
    va_start(ap, fmt); n = vfprintf(f, fmt, ap); va_end(ap);
    return n;
}
static int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap; int n;
    va_start(ap, fmt); n = vsnprintf(buf, 0x7FFFFFFF, fmt, ap); va_end(ap);
    return n;
}
static int snprintf(char *buf, size_t cap, const char *fmt, ...)
{
    va_list ap; int n;
    va_start(ap, fmt); n = vsnprintf(buf, cap, fmt, ap); va_end(ap);
    return n;
}

/* ---- characters and lines */
static int fputc(int c, FILE *f)
{
    if (f->mode == 1) { if (os->fputc(f->h, c) < 0) { f->err = 1; return EOF; } }
    else if (f->mode == 2) os->putc(c);
    else return EOF;
    return c & 255;
}
static int putc(int c, FILE *f) { return fputc(c, f); }
static int putchar(int c) { return fputc(c, stdout); }
static int fputs(const char *s, FILE *f)
{
    for (; *s; s++) if (fputc(*s, f) == EOF) return EOF;
    return 0;
}
static int puts(const char *s) { fputs(s, stdout); fputc('\n', stdout); return 0; }
static int fgetc(FILE *f)
{
    int c;
    if (f->unget != -2) { c = f->unget; f->unget = -2; return c; }
    if (f->mode == 0) { c = os->fgetc(f->h); if (c < 0) { f->eof = 1; return EOF; } return c; }
    if (f->mode == 3 && os->stdin_redirected()) {                    /* `prog < file`, `a | prog`: the lines of the input */
        static char line[DOS_LINE_MAX + 2];
        static int pos = 0, len = 0;
        if (pos >= len) {
            if (os->getline(line, DOS_LINE_MAX) < 0) { f->eof = 1; return EOF; }
            for (len = 0; line[len] != '\0'; len++) ;
            line[len++] = '\n';
            pos = 0;
        }
        return line[pos++];
    }
    if (f->mode == 3) {
        c = os->getkey();
        if (c == DOS_KEY_ENTER) c = '\n';
        if (c == 26 || c == 4) { f->eof = 1; return EOF; }          /* Ctrl-Z, Ctrl-D */
        if (c < 0 || c > 255) return fgetc(f);                       /* cursor keys and the like are skipped */
        os->putc(c);
        return c;
    }
    return EOF;
}
static int getc(FILE *f) { return fgetc(f); }
static int getchar(void) { return fgetc(stdin); }
static int ungetc(int c, FILE *f) { if (c == EOF) return EOF; f->unget = c; f->eof = 0; return c; }
static char *fgets(char *s, int n, FILE *f)
{
    int i = 0, c;
    if (n <= 0) return 0;
    while (i < n - 1) {
        c = fgetc(f);
        if (c == EOF) break;
        s[i++] = (char)c;
        if (c == '\n') break;
    }
    if (i == 0) return 0;
    s[i] = 0;
    return s;
}

/* ---- files */
static FILE *fopen(const char *name, const char *mode)
{
    FILE *f;
    int h, w;
    if (mode[0] == 'r') w = 0;
    else if (mode[0] == 'w') w = 1;
    else return 0;                          /* "a": no append on V32DOS files */
    h = os->fopen((char *)name, w);
    if (h < 0) return 0;
    f = (FILE *)os->malloc(sizeof(FILE));
    if (!f) { os->fclose(h); return 0; }
    f->h = h; f->mode = w; f->eof = 0; f->err = 0; f->unget = -2;
    return f;
}
static int fclose(FILE *f)
{
    int r = 0;
    if (f == stdout || f == stdin) return 0;
    if (os->fclose(f->h) < 0) r = EOF;
    os->free(f);
    return r;
}
static int fflush(FILE *f) { if (f == stdout) os->flush(); return 0; }
static int feof(FILE *f) { return f->eof; }
static int ferror(FILE *f) { return f->err; }
static void clearerr(FILE *f) { f->eof = f->err = 0; }
static size_t fread(void *p, size_t size, size_t n, FILE *f)
{
    char *d = (char *)p;
    size_t i, k, total = size * n;
    int c;
    for (i = 0; i < total; i++) {
        c = fgetc(f);
        if (c == EOF) break;
        d[i] = (char)c;
    }
    k = size ? i / size : 0;
    return k;
}
static size_t fwrite(const void *p, size_t size, size_t n, FILE *f)
{
    const char *s = (const char *)p;
    size_t i, total = size * n;
    for (i = 0; i < total; i++)
        if (fputc(s[i], f) == EOF) break;
    return size ? i / size : 0;
}
static int remove(const char *name) { return os->delete((char *)name) < 0 ? -1 : 0; }
static int rename(const char *a, const char *b) { return os->rename((char *)a, (char *)b) < 0 ? -1 : 0; }
static void perror(const char *s) { if (s && *s) { os->puts((char *)s); os->puts(": "); } os->print_error(); }
#endif
