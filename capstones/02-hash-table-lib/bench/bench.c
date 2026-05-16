/*
 * bench.c — benchmark libkht against:
 *   1) POSIX hsearch_r (linked into glibc)
 *   2) A naive linked-list-of-buckets hash table
 *
 * Workload: insert N entries, look up each twice, delete half.
 */

#define _GNU_SOURCE 1
#define _POSIX_C_SOURCE 200809L

#include "../include/kht.h"

#include <search.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define N_DEFAULT 200000

static double mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

/* --- naive list-of-buckets table for comparison --- */
typedef struct ll_node { char *key; void *val; struct ll_node *next; } ll_node_t;
typedef struct { ll_node_t **buckets; size_t cap; size_t size; } ll_t;

static unsigned ll_hash(const char *s, size_t cap)
{
    unsigned h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h % (unsigned)cap;
}
static ll_t *ll_new(size_t cap) { ll_t *t = calloc(1, sizeof *t); t->buckets = calloc(cap, sizeof *t->buckets); t->cap = cap; return t; }
static void ll_free(ll_t *t) {
    for (size_t i = 0; i < t->cap; i++) {
        ll_node_t *n = t->buckets[i];
        while (n) { ll_node_t *nx = n->next; free(n->key); free(n); n = nx; }
    }
    free(t->buckets); free(t);
}
static int ll_put(ll_t *t, const char *k, void *v) {
    unsigned b = ll_hash(k, t->cap);
    for (ll_node_t *n = t->buckets[b]; n; n = n->next) if (!strcmp(n->key, k)) { n->val = v; return 0; }
    ll_node_t *n = malloc(sizeof *n); n->key = strdup(k); n->val = v; n->next = t->buckets[b]; t->buckets[b] = n; t->size++; return 1;
}
static void *ll_get(const ll_t *t, const char *k) {
    unsigned b = ll_hash(k, t->cap);
    for (ll_node_t *n = t->buckets[b]; n; n = n->next) if (!strcmp(n->key, k)) return n->val;
    return NULL;
}
static int ll_del(ll_t *t, const char *k) {
    unsigned b = ll_hash(k, t->cap);
    ll_node_t **p = &t->buckets[b];
    while (*p) { if (!strcmp((*p)->key, k)) { ll_node_t *n = *p; *p = n->next; free(n->key); free(n); t->size--; return 1; } p = &(*p)->next; }
    return 0;
}

/* --- generate keys --- */
static char **gen_keys(int n)
{
    char **keys = malloc((size_t)n * sizeof *keys);
    for (int i = 0; i < n; i++) {
        char buf[32];
        snprintf(buf, sizeof buf, "key-%d-%x", i, (unsigned)(i * 2654435769u));
        keys[i] = strdup(buf);
    }
    return keys;
}

int main(int argc, char **argv)
{
    int N = (argc >= 2) ? atoi(argv[1]) : N_DEFAULT;
    if (N <= 0) N = N_DEFAULT;

    char **keys = gen_keys(N);
    long sink = 0;
    double t0, t1;

    printf("\nbench: N=%d\n", N);
    printf("  %-12s  %10s  %10s  %10s\n", "impl", "insert", "lookup", "delete");

    /* --- kht_str --- */
    {
        kht_str *t = kht_str_new((size_t)N);
        t0 = mono();
        for (int i = 0; i < N; i++) kht_str_put(t, keys[i], (void *)(intptr_t)(i+1));
        t1 = mono(); double ins = t1 - t0;
        t0 = mono();
        for (int i = 0; i < N; i++) sink += (intptr_t)kht_str_get(t, keys[i]);
        t1 = mono(); double look = t1 - t0;
        t0 = mono();
        for (int i = 0; i < N / 2; i++) kht_str_del(t, keys[i]);
        t1 = mono(); double del = t1 - t0;
        printf("  %-12s  %10.4f  %10.4f  %10.4f  (max_probe=%zu, load=%.3f)\n",
               "kht_str", ins, look, del, kht_str_max_probe(t), kht_str_load(t));
        kht_str_free(t);
    }

    /* --- linked-list buckets --- */
    {
        ll_t *t = ll_new((size_t)N * 2);
        t0 = mono();
        for (int i = 0; i < N; i++) ll_put(t, keys[i], (void *)(intptr_t)(i+1));
        t1 = mono(); double ins = t1 - t0;
        t0 = mono();
        for (int i = 0; i < N; i++) sink += (intptr_t)ll_get(t, keys[i]);
        t1 = mono(); double look = t1 - t0;
        t0 = mono();
        for (int i = 0; i < N / 2; i++) ll_del(t, keys[i]);
        t1 = mono(); double del = t1 - t0;
        printf("  %-12s  %10.4f  %10.4f  %10.4f\n", "list-buckets", ins, look, del);
        ll_free(t);
    }

    /* --- POSIX hsearch_r --- */
    {
        struct hsearch_data h = {0};
        if (hcreate_r((size_t)N * 2, &h) == 0) {
            perror("hcreate_r"); goto end;
        }
        t0 = mono();
        for (int i = 0; i < N; i++) {
            ENTRY e = { .key = keys[i], .data = (void *)(intptr_t)(i+1) };
            ENTRY *r;
            hsearch_r(e, ENTER, &r, &h);
        }
        t1 = mono(); double ins = t1 - t0;
        t0 = mono();
        for (int i = 0; i < N; i++) {
            ENTRY e = { .key = keys[i] };
            ENTRY *r;
            if (hsearch_r(e, FIND, &r, &h)) sink += (intptr_t)r->data;
        }
        t1 = mono(); double look = t1 - t0;
        /* hsearch_r has no delete API */
        printf("  %-12s  %10.4f  %10.4f  %10s\n", "hsearch_r", ins, look, "n/a");
        hdestroy_r(&h);
    }

end:
    /* avoid optimiser dropping the loops */
    if (sink == 0xC0FFEE) printf("(sink=%ld)\n", sink);

    for (int i = 0; i < N; i++) free(keys[i]);
    free(keys);
    return 0;
}
