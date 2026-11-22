/* string.h -- the string functions for a program built with CC (C:\INC\STRING.H). Header only: every function is static,
 * so the ones a program does not call are dropped. Plain C, no libc (docs/CC.md, "The C library for CC programs"). */
#ifndef _V32DOS_STRING_H
#define _V32DOS_STRING_H
#include <stddef.h>

static void *memcpy(void *d, const void *s, size_t n)
{
    char *dd = (char *)d; const char *ss = (const char *)s;
    while (n--) *dd++ = *ss++;
    return d;
}
static void *memmove(void *d, const void *s, size_t n)
{
    char *dd = (char *)d; const char *ss = (const char *)s;
    if (dd < ss) { while (n--) *dd++ = *ss++; }
    else { dd += n; ss += n; while (n--) *--dd = *--ss; }
    return d;
}
static void *memset(void *d, int c, size_t n)
{
    char *dd = (char *)d;
    while (n--) *dd++ = (char)c;
    return d;
}
static int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    for (; n; n--, x++, y++)
        if (*x != *y) return *x - *y;
    return 0;
}
static void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = (const unsigned char *)s;
    for (; n; n--, p++)
        if (*p == (unsigned char)c) return (void *)p;
    return 0;
}
static size_t strlen(const char *s)
{
    const char *p = s;
    while (*p) p++;
    return (size_t)(p - s);
}
static char *strcpy(char *d, const char *s)
{
    char *r = d;
    while ((*d++ = *s++) != 0) ;
    return r;
}
static char *strncpy(char *d, const char *s, size_t n)
{
    char *r = d;
    for (; n && *s; n--) *d++ = *s++;
    while (n--) *d++ = 0;
    return r;
}
static char *strcat(char *d, const char *s)
{
    char *r = d;
    while (*d) d++;
    while ((*d++ = *s++) != 0) ;
    return r;
}
static char *strncat(char *d, const char *s, size_t n)
{
    char *r = d;
    while (*d) d++;
    for (; n && *s; n--) *d++ = *s++;
    *d = 0;
    return r;
}
static int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (*a != *b) return (unsigned char)*a - (unsigned char)*b;
        if (!*a) return 0;
    }
    return 0;
}
static char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c) return (char *)s;
        if (!*s) return 0;
    }
}
static char *strrchr(const char *s, int c)
{
    const char *r = 0;
    for (;; s++) {
        if (*s == (char)c) r = s;
        if (!*s) return (char *)r;
    }
}
static char *strstr(const char *h, const char *n)
{
    size_t k = strlen(n);
    if (!k) return (char *)h;
    for (; *h; h++)
        if (*h == *n && strncmp(h, n, k) == 0) return (char *)h;
    return 0;
}
static size_t strspn(const char *s, const char *set)
{
    size_t n = 0;
    for (; s[n] && strchr(set, s[n]); n++) ;
    return n;
}
static size_t strcspn(const char *s, const char *set)
{
    size_t n = 0;
    for (; s[n] && !strchr(set, s[n]); n++) ;
    return n;
}
static char *strpbrk(const char *s, const char *set)
{
    for (; *s; s++)
        if (strchr(set, *s)) return (char *)s;
    return 0;
}
static int strcasecmp(const char *a, const char *b)
{
    int x, y;
    for (;; a++, b++) {
        x = *a; y = *b;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y || !x) return x - y;
    }
}
#endif
