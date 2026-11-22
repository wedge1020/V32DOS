/* stdlib.h -- a part of the C library for a program built with CC (C:\INC\STDLIB.H), header only. Memory comes from the
 * system's heap (os->malloc / os->free, in words: a char is a word here, so a size in bytes is the same number).
 * Not here: exit/abort/atexit (a program ends by returning from main), getenv, system (use os->exec), floating point. */
#ifndef _V32DOS_STDLIB_H
#define _V32DOS_STDLIB_H
#include <stddef.h>
#include "dosmod.h"

#define RAND_MAX 32767
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

/* a block is one word longer than asked: the first word keeps the size (realloc needs it) */
static void *malloc(size_t n)
{
    int *p = (int *)os->malloc((int)n + 1);
    if (!p) return 0;
    p[0] = (int)n;
    return p + 1;
}
static void free(void *p)
{
    if (p) os->free((int *)p - 1);
}
static void *calloc(size_t a, size_t b)
{
    size_t n = a * b, i;
    char *p = (char *)malloc(n);
    if (p) for (i = 0; i < n; i++) p[i] = 0;
    return p;
}
static void *realloc(void *old, size_t n)
{
    char *q, *o = (char *)old;
    size_t have, i;
    if (!old) return malloc(n);
    have = (size_t)((int *)old)[-1];
    if (n <= have) return old;
    q = (char *)malloc(n);
    if (!q) return 0;
    for (i = 0; i < have; i++) q[i] = o[i];
    free(old);
    return q;
}
static int abs(int x)    { return x < 0 ? -x : x; }
static long labs(long x) { return x < 0 ? -x : x; }
static long strtol(const char *s, char **end, int base)
{
    long v = 0; int neg = 0, d;
    while (*s == ' ' || (*s >= 9 && *s <= 13)) s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { s += 2; base = 16; }
    else if (base == 0) base = s[0] == '0' ? 8 : 10;
    for (;; s++) {
        d = *s >= '0' && *s <= '9' ? *s - '0' : *s >= 'a' && *s <= 'z' ? *s - 'a' + 10 : *s >= 'A' && *s <= 'Z' ? *s - 'A' + 10 : 99;
        if (d >= base) break;
        v = v * base + d;
    }
    if (end) *end = (char *)s;
    return neg ? -v : v;
}
static unsigned long strtoul(const char *s, char **end, int base) { return (unsigned long)strtol(s, end, base); }
static int atoi(const char *s)  { return (int)strtol(s, 0, 10); }
static long atol(const char *s) { return strtol(s, 0, 10); }

static unsigned int _v32_rand_state = 1;
static void srand(unsigned int seed) { _v32_rand_state = seed; }
static int rand(void)
{
    _v32_rand_state = _v32_rand_state * 1103515245u + 12345u;
    return (int)((_v32_rand_state >> 16) & 0x7FFF);
}

/* an insertion-free heapsort-less simple version: shell sort, in place, stable enough for small arrays */
static void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    char *a = (char *)base, t;
    size_t gap, i, j, k;
    for (gap = n / 2; gap > 0; gap /= 2)
        for (i = gap; i < n; i++)
            for (j = i; j >= gap && cmp(a + (j - gap) * size, a + j * size) > 0; j -= gap)
                for (k = 0; k < size; k++) {
                    t = a[(j - gap) * size + k];
                    a[(j - gap) * size + k] = a[j * size + k];
                    a[j * size + k] = t;
                }
}
static void *bsearch(const void *key, const void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    size_t lo = 0, hi = n, mid;
    int c;
    while (lo < hi) {
        mid = (lo + hi) / 2;
        c = cmp(key, (const char *)base + mid * size);
        if (c == 0) return (void *)((const char *)base + mid * size);
        if (c < 0) hi = mid; else lo = mid + 1;
    }
    return 0;
}
#endif
