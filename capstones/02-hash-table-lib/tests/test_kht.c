#include "../include/kht.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); fails++; } } while (0)

/* helper: cast int -> void* */
#define IP(n) ((void *)(intptr_t)(n))

static void test_str_basic(void)
{
    kht_str *t = kht_str_new(8);
    CHECK(t);
    CHECK(kht_str_size(t) == 0);
    CHECK(kht_str_get(t, "x") == NULL);
    CHECK(kht_str_has(t, "x") == 0);

    CHECK(kht_str_put(t, "a", IP(1)) == 1);
    CHECK(kht_str_put(t, "b", IP(2)) == 1);
    CHECK(kht_str_put(t, "c", IP(3)) == 1);
    CHECK(kht_str_size(t) == 3);

    CHECK((intptr_t)kht_str_get(t, "a") == 1);
    CHECK((intptr_t)kht_str_get(t, "b") == 2);
    CHECK((intptr_t)kht_str_get(t, "c") == 3);
    CHECK(kht_str_has(t, "a") == 1);
    CHECK(kht_str_has(t, "nope") == 0);

    /* update */
    CHECK(kht_str_put(t, "a", IP(99)) == 0);
    CHECK(kht_str_size(t) == 3);
    CHECK((intptr_t)kht_str_get(t, "a") == 99);

    /* delete */
    CHECK(kht_str_del(t, "b") == 1);
    CHECK(kht_str_size(t) == 2);
    CHECK(kht_str_get(t, "b") == NULL);
    CHECK(kht_str_del(t, "b") == 0);

    kht_str_free(t);
}

static void test_str_resize(void)
{
    kht_str *t = kht_str_new(4);
    size_t old_cap = kht_str_cap(t);
    char key[32];
    for (int i = 0; i < 1000; i++) {
        snprintf(key, sizeof key, "k%d", i);
        CHECK(kht_str_put(t, key, IP(i)) == 1);
    }
    CHECK(kht_str_size(t) == 1000);
    CHECK(kht_str_cap(t) > old_cap);
    CHECK(kht_str_load(t) < 0.76);

    for (int i = 0; i < 1000; i++) {
        snprintf(key, sizeof key, "k%d", i);
        CHECK((intptr_t)kht_str_get(t, key) == i);
    }
    kht_str_free(t);
}

static void test_str_iter(void)
{
    kht_str *t = kht_str_new(8);
    kht_str_put(t, "a", IP(1));
    kht_str_put(t, "b", IP(2));
    kht_str_put(t, "c", IP(3));
    kht_str_iter it; kht_str_iter_init(t, &it);
    const char *k; void *v;
    int n = 0;
    long sum = 0;
    while (kht_str_iter_next(t, &it, &k, &v)) {
        n++;
        sum += (intptr_t)v;
    }
    CHECK(n == 3);
    CHECK(sum == 6);
    kht_str_free(t);
}

static void test_str_clear(void)
{
    kht_str *t = kht_str_new(8);
    for (int i = 0; i < 50; i++) {
        char k[16]; snprintf(k, sizeof k, "x%d", i);
        kht_str_put(t, k, IP(i));
    }
    size_t cap = kht_str_cap(t);
    kht_str_clear(t);
    CHECK(kht_str_size(t) == 0);
    CHECK(kht_str_cap(t) == cap);
    CHECK(kht_str_get(t, "x0") == NULL);
    kht_str_free(t);
}

/* Stress: alternating insert and delete to keep size~50% but exercise
 * Robin Hood's back-shift across many cycles. */
static void test_str_stress(void)
{
    srand(42);
    kht_str *t = kht_str_new(64);
    char key[32];
    for (int round = 0; round < 50000; round++) {
        snprintf(key, sizeof key, "k%d", rand() % 500);
        if (rand() & 1) kht_str_put(t, key, IP(round));
        else            kht_str_del(t, key);
    }
    /* validate: every claimed key should look up. */
    kht_str_iter it; kht_str_iter_init(t, &it);
    const char *k; void *v;
    while (kht_str_iter_next(t, &it, &k, &v)) {
        CHECK((intptr_t)kht_str_get(t, k) == (intptr_t)v);
    }
    kht_str_free(t);
}

static void test_int64_basic(void)
{
    kht_int64 *t = kht_int64_new(8);
    CHECK(kht_int64_size(t) == 0);
    CHECK(kht_int64_put(t, 1, IP(11)) == 1);
    CHECK(kht_int64_put(t, 2, IP(22)) == 1);
    CHECK((intptr_t)kht_int64_get(t, 1) == 11);
    CHECK(kht_int64_put(t, 1, IP(99)) == 0);    /* update */
    CHECK((intptr_t)kht_int64_get(t, 1) == 99);
    CHECK(kht_int64_del(t, 1) == 1);
    CHECK(kht_int64_get(t, 1) == NULL);

    /* key=0 is a valid key */
    CHECK(kht_int64_put(t, 0, IP(7)) == 1);
    CHECK((intptr_t)kht_int64_get(t, 0) == 7);
    /* negative keys */
    CHECK(kht_int64_put(t, -42, IP(-1)) == 1);
    CHECK((intptr_t)kht_int64_get(t, -42) == -1);

    kht_int64_free(t);
}

static void test_int64_stress(void)
{
    srand(1);
    kht_int64 *t = kht_int64_new(64);
    for (int i = 0; i < 100000; i++) {
        kht_int64_put(t, i, IP(i));
    }
    CHECK(kht_int64_size(t) == 100000);
    CHECK(kht_int64_max_probe(t) <= 30);    /* Robin Hood keeps this low */
    for (int i = 0; i < 100000; i++) {
        CHECK((intptr_t)kht_int64_get(t, i) == i);
    }
    for (int i = 0; i < 100000; i += 2) {
        CHECK(kht_int64_del(t, i) == 1);
    }
    CHECK(kht_int64_size(t) == 50000);
    for (int i = 1; i < 100000; i += 2) {
        CHECK((intptr_t)kht_int64_get(t, i) == i);
    }
    for (int i = 0; i < 100000; i += 2) {
        CHECK(kht_int64_get(t, i) == NULL);
    }
    kht_int64_free(t);
}

int main(void)
{
    test_str_basic();
    test_str_resize();
    test_str_iter();
    test_str_clear();
    test_str_stress();
    test_int64_basic();
    test_int64_stress();
    printf("test_kht: %s (%d failures)\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}
