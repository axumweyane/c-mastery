/*
 * strings.c — reimplementations of common <string.h> functions, plus a
 * harness that fuzzes them against libc on random inputs to prove they
 * agree.
 *
 * Each `my_*` function is named to avoid colliding with libc's. We
 * deliberately do NOT include <string.h> inside the implementations to
 * make sure we're not accidentally calling libc.
 *
 * Usage:
 *   ./strings --selftest        # run a curated suite
 *   ./strings --fuzz N          # N random rounds vs libc
 */

#define _POSIX_C_SOURCE 200809L

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>     /* for libc comparison only; not used inside my_* */
#include <time.h>

/* ---- my_strlen ---- */
static size_t my_strlen(const char *s)
{
    const char *p = s;
    while (*p) p++;
    return (size_t)(p - s);
}

/* ---- my_strcpy: COPIES INCLUDING the NUL terminator. UB if src and dst overlap. */
static char *my_strcpy(char *dst, const char *src)
{
    char *d = dst;
    while ((*d++ = *src++) != '\0') { }
    return dst;
}

/* ---- my_strncpy: classic POSIX behaviour — DOES NOT NUL-terminate if src is
 * longer than n; PADS with NULs if shorter. This is the API footgun. */
static char *my_strncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    while (i < n && src[i] != '\0') { dst[i] = src[i]; i++; }
    while (i < n) { dst[i++] = '\0'; }
    return dst;
}

/* ---- my_strlcpy (BSD): always NUL-terminates, returns intended length. */
static size_t my_strlcpy(char *dst, const char *src, size_t cap)
{
    size_t srclen = my_strlen(src);
    if (cap > 0) {
        size_t copy = (srclen < cap - 1) ? srclen : cap - 1;
        for (size_t i = 0; i < copy; i++) dst[i] = src[i];
        dst[copy] = '\0';
    }
    return srclen;
}

/* ---- my_strcmp ---- */
static int my_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static int my_strncmp(const char *a, const char *b, size_t n)
{
    while (n && *a && *a == *b) { a++; b++; n--; }
    if (n == 0) return 0;
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/* ---- my_strchr ---- */
static char *my_strchr(const char *s, int c)
{
    char target = (char)c;
    for (;;) {
        if (*s == target) return (char *)(uintptr_t)s;
        if (*s == '\0') return NULL;
        s++;
    }
}

/* ---- my_strstr: naive O(n*m) but bounded by short needles in practice ---- */
static char *my_strstr(const char *hay, const char *ndl)
{
    if (!*ndl) return (char *)(uintptr_t)hay;
    for (; *hay; hay++) {
        const char *h = hay, *n = ndl;
        while (*n && *h == *n) { h++; n++; }
        if (!*n) return (char *)(uintptr_t)hay;
    }
    return NULL;
}

/* ---- my_strtok_r: the reentrant version. *saveptr is the cursor.
 * Initial call: pass str=string-to-tokenise.
 * Subsequent: pass str=NULL.  delim chars are SET of chars to split on. */
static char *my_strtok_r(char *str, const char *delim, char **saveptr)
{
    if (str == NULL) str = *saveptr;
    if (str == NULL) return NULL;

    /* skip leading delimiters */
    while (*str && my_strchr(delim, *str) != NULL) str++;
    if (*str == '\0') { *saveptr = NULL; return NULL; }

    char *start = str;
    while (*str && my_strchr(delim, *str) == NULL) str++;
    if (*str == '\0') { *saveptr = NULL; }
    else { *str = '\0'; *saveptr = str + 1; }
    return start;
}

/* ---- selftest ---- */

#define ASSERT(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); failures++; } \
    else passes++; \
} while (0)

static int run_selftest(void)
{
    int passes = 0, failures = 0;

    /* strlen */
    ASSERT(my_strlen("") == 0);
    ASSERT(my_strlen("hello") == 5);
    ASSERT(my_strlen("a\0b") == 1);

    /* strcpy */
    char buf[16];
    my_strcpy(buf, "abc");
    ASSERT(strcmp(buf, "abc") == 0);

    /* strncpy: TRUNCATES, no NUL */
    char b2[4];
    memset(b2, 'X', sizeof b2);
    my_strncpy(b2, "abcdef", 3);
    ASSERT(b2[0] == 'a' && b2[1] == 'b' && b2[2] == 'c' && b2[3] == 'X');

    /* strncpy: PADS with NUL */
    char b3[8];
    memset(b3, 'X', sizeof b3);
    my_strncpy(b3, "ab", 6);
    ASSERT(memcmp(b3, "ab\0\0\0\0", 6) == 0);
    ASSERT(b3[6] == 'X');  /* untouched */

    /* strlcpy: always NUL-terminates */
    char b4[5];
    size_t r = my_strlcpy(b4, "abcdef", sizeof b4);
    ASSERT(r == 6);
    ASSERT(strcmp(b4, "abcd") == 0);

    /* strcmp / strncmp */
    ASSERT(my_strcmp("abc", "abc") == 0);
    ASSERT(my_strcmp("abc", "abd") < 0);
    ASSERT(my_strcmp("abd", "abc") > 0);
    ASSERT(my_strncmp("abcdef", "abcxyz", 3) == 0);
    ASSERT(my_strncmp("abcdef", "abcxyz", 4) < 0);

    /* strchr / strstr */
    ASSERT(my_strchr("hello", 'l') == strchr("hello", 'l'));
    ASSERT(my_strchr("hello", 'z') == NULL);
    ASSERT(my_strstr("hello world", "world") == strstr("hello world", "world"));
    ASSERT(my_strstr("hello", "xx") == NULL);
    ASSERT(my_strstr("anything", "") == (char *)(uintptr_t)"anything");

    /* strtok_r */
    char src[] = "a,b,,c,";
    char *save = NULL;
    char *t = my_strtok_r(src, ",", &save); ASSERT(t && strcmp(t, "a") == 0);
    t = my_strtok_r(NULL, ",", &save);      ASSERT(t && strcmp(t, "b") == 0);
    t = my_strtok_r(NULL, ",", &save);      ASSERT(t && strcmp(t, "c") == 0);
    t = my_strtok_r(NULL, ",", &save);      ASSERT(t == NULL);

    /* strtok_r: only delimiters */
    char src2[] = ",,,,";
    save = NULL;
    ASSERT(my_strtok_r(src2, ",", &save) == NULL);

    /* strtok_r: multi-char delimiter set */
    char src3[] = "alpha-beta_gamma";
    save = NULL;
    t = my_strtok_r(src3, "-_", &save); ASSERT(t && strcmp(t, "alpha") == 0);
    t = my_strtok_r(NULL, "-_", &save); ASSERT(t && strcmp(t, "beta") == 0);
    t = my_strtok_r(NULL, "-_", &save); ASSERT(t && strcmp(t, "gamma") == 0);

    printf("selftest: %d passes, %d failures\n", passes, failures);
    return failures == 0 ? 0 : 1;
}

/* ---- fuzz against libc ---- */

static char rand_char(void)
{
    /* printable-ish ASCII to keep traces readable */
    return (char)(0x21 + (rand() & 0x5F));
}

static void rand_string(char *buf, size_t n)
{
    size_t L = (size_t)(rand() % (int)n);
    for (size_t i = 0; i < L; i++) buf[i] = rand_char();
    buf[L] = '\0';
}

static int run_fuzz(int rounds)
{
    char a[64], b[64];
    int fails = 0;

    for (int r = 0; r < rounds; r++) {
        rand_string(a, sizeof a);
        rand_string(b, sizeof b);

        if (my_strlen(a) != strlen(a)) { fprintf(stderr, "strlen mismatch on '%s'\n", a); fails++; }

        int cm = my_strcmp(a, b);
        int cl = strcmp(a, b);
        if ((cm > 0) != (cl > 0) || (cm < 0) != (cl < 0)) {
            fprintf(stderr, "strcmp sign mismatch on '%s' vs '%s'\n", a, b);
            fails++;
        }

        /* strchr against a random byte */
        char c = (char)(0x21 + (rand() & 0x5F));
        if (my_strchr(a, c) != strchr(a, c)) {
            fprintf(stderr, "strchr mismatch on '%s', '%c'\n", a, c);
            fails++;
        }

        /* strstr */
        char needle[8];
        rand_string(needle, sizeof needle);
        if (my_strstr(a, needle) != strstr(a, needle)) {
            fprintf(stderr, "strstr mismatch: hay='%s' ndl='%s'\n", a, needle);
            fails++;
        }
    }
    printf("fuzz: %d rounds, %d failures\n", rounds, fails);
    return fails == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 1) { fputs("usage: strings --selftest | --fuzz [N]\n", stderr); return 1; }
    if (strcmp(argv[1], "--selftest") == 0) return run_selftest();
    if (strcmp(argv[1], "--fuzz") == 0) {
        int rounds = (argc >= 3) ? atoi(argv[2]) : 10000;
        srand(rounds == 0 ? 1 : (unsigned)rounds);  /* deterministic per N */
        if (rounds <= 0) rounds = 10000;
        return run_fuzz(rounds);
    }
    fputs("usage: strings --selftest | --fuzz [N]\n", stderr);
    return 1;
}
