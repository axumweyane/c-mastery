#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void  *kmalloc(size_t);
extern void   kfree(void *);
extern void  *kcalloc(size_t, size_t);
extern void  *krealloc(void *, size_t);
extern size_t kmalloc_usable_size(void *);

static int fails = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void test_basic(void)
{
    void *p = kmalloc(100);
    CHECK(p);
    CHECK(kmalloc_usable_size(p) >= 100);
    memset(p, 0xAB, 100);
    kfree(p);
}

static void test_calloc(void)
{
    char *p = kcalloc(64, 8);
    CHECK(p);
    for (int i = 0; i < 64 * 8; i++) CHECK(p[i] == 0);
    kfree(p);
}

static void test_realloc(void)
{
    char *p = kmalloc(32);
    for (int i = 0; i < 32; i++) p[i] = (char)i;
    char *q = krealloc(p, 256);
    CHECK(q);
    for (int i = 0; i < 32; i++) CHECK(q[i] == (char)i);
    /* shrink */
    char *r = krealloc(q, 8);
    CHECK(r);
    for (int i = 0; i < 8; i++) CHECK(r[i] == (char)i);
    kfree(r);
    /* realloc NULL == malloc */
    char *s = krealloc(NULL, 16);
    CHECK(s);
    kfree(s);
    /* realloc size 0 == free, return NULL */
    char *t = kmalloc(16);
    CHECK(krealloc(t, 0) == NULL);
}

static void test_many(void)
{
    void *ptrs[1000];
    for (int i = 0; i < 1000; i++) {
        ptrs[i] = kmalloc((size_t)(i % 300 + 1));
        CHECK(ptrs[i]);
        memset(ptrs[i], i & 0xFF, (size_t)(i % 300 + 1));
    }
    /* re-read */
    for (int i = 0; i < 1000; i++) {
        unsigned char *p = ptrs[i];
        size_t L = (size_t)(i % 300 + 1);
        for (size_t k = 0; k < L; k++) CHECK(p[k] == (unsigned char)(i & 0xFF));
    }
    /* free in mixed order */
    for (int i = 0; i < 1000; i += 2) kfree(ptrs[i]);
    for (int i = 1; i < 1000; i += 2) kfree(ptrs[i]);
}

static void test_big(void)
{
    void *p = kmalloc(1024 * 1024);  /* 1 MB - goes through mmap path */
    CHECK(p);
    memset(p, 0x5A, 1024 * 1024);
    kfree(p);
}

static void test_zero(void)
{
    /* malloc(0) is impl-defined; ours returns NULL */
    CHECK(kmalloc(0) == NULL);
    /* free(NULL) is a no-op */
    kfree(NULL);
}

static void test_stress(void)
{
    /* Allocate and free in a pattern that exercises the free list. */
    void *p[100];
    for (int round = 0; round < 50; round++) {
        for (int i = 0; i < 100; i++) p[i] = kmalloc((size_t)(round * 8 + 17));
        for (int i = 0; i < 100; i++) kfree(p[i]);
    }
}

int main(void)
{
    test_basic();
    test_calloc();
    test_realloc();
    test_many();
    test_big();
    test_zero();
    test_stress();
    printf("test_kmalloc: %s (%d failures)\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}
