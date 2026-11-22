/* libtest.c -- a program for CC that uses the C library headers of C:\INC (STDIO.H, STRING.H, CTYPE.H, STDLIB.H):
 *     CC LIBTEST.C        then        LIBTEST [text]
 * tests/session15.txt compiles and runs it; the host tools build the same file (tests/ccdiff.sh). */
#include "dosmod.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

static int by_value(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

void main(void)
{
    char buf[64], word[16];
    int nums[8] = { 42, 7, 19, 3, 88, 1, 56, 23 };
    int i, key = 56, *hit;
    FILE *f;
    char *p;

    printf("printf: [%5d] [%-5d] [%05d] [%+d] [%x] [%X] [%#x] [%o] [%c] [%s]\n", 42, 42, 42, 42, 255, 255, 255, 8, 'Z', "str");
    printf("width:  [%8s] [%-8s] [%.3s] [%*d] [%u] [%d]\n", "right", "left", "truncate", 6, 77, 4000000000u, -2147483647 - 1);
    snprintf(buf, sizeof buf, "%s-%d", "snp", 12345);
    printf("snprintf: %s (%d chars)\n", buf, (int)strlen(buf));
    snprintf(word, 6, "%s", "overflowing");
    printf("cut: %s\n", word);

    strcpy(buf, "Hello");
    strcat(buf, ", World");
    printf("string: %s %d %d %d\n", buf, (int)strlen(buf), strcmp("abc", "abd") < 0, strncmp("abcdef", "abcxyz", 3));
    p = strstr(buf, "World");
    printf("strstr: %s; strchr: %s; strrchr: %s\n", p ? p : "(none)", strchr(buf, 'o'), strrchr(buf, 'o'));
    for (i = 0; buf[i]; i++)
        buf[i] = (char)(islower(buf[i]) ? toupper(buf[i]) : tolower(buf[i]));
    printf("case: %s digits=%d alpha=%d\n", buf, isdigit('7'), isalpha('7'));

    qsort(nums, 8, sizeof(int), by_value);
    printf("qsort:");
    for (i = 0; i < 8; i++)
        printf(" %d", nums[i]);
    hit = (int *)bsearch(&key, nums, 8, sizeof(int), by_value);
    printf("\nbsearch 56: index %d; atoi %d; strtol %d\n", hit ? (int)(hit - nums) : -1, atoi("  -321x"), (int)strtol("ff", 0, 16));

    p = (char *)malloc(10);
    strcpy(p, "grown");
    p = (char *)realloc(p, 40);
    strcat(p, " and moved");
    printf("heap: %s\n", p);
    free(p);

    f = fopen("LIBTEST.TMP", "w");
    if (f) {
        fprintf(f, "line one\nline %d\n", 2);
        fclose(f);
    }
    f = fopen("LIBTEST.TMP", "r");
    if (f) {
        while (fgets(buf, sizeof buf, f))
            printf("file: %s", buf);
        printf("eof=%d\n", feof(f));
        fclose(f);
    }
    remove("LIBTEST.TMP");
    printf("args: [%s]\n", os->args);
    puts("done");
}
