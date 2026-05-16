/*
 * challenge.c — free-list pool allocator (fixed-size blocks).
 *
 * Pool API:
 *   pool_create(block_size, block_count)
 *   pool_alloc(p)      pop one free block
 *   pool_free(p, b)    push a block back onto the free list
 *   pool_destroy(p)
 *
 * Trick: when a block is "free" we use its first sizeof(void*) bytes as
 * the "next free block" pointer. The free list lives *inside* the unused
 * blocks themselves — zero per-block bookkeeping overhead.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct pool {
    unsigned char *base;
    size_t         block_size;
    size_t         block_count;
    void          *free_head;    /* first free block (or NULL) */
    size_t         in_use;       /* tracked for debugging */
} pool_t;

static pool_t *pool_create(size_t block_size, size_t block_count)
{
    /* round block_size up to at least sizeof(void*) and align it */
    size_t bs = block_size;
    if (bs < sizeof(void *)) bs = sizeof(void *);
    bs = (bs + (sizeof(void *) - 1)) & ~(sizeof(void *) - 1);

    pool_t *p = malloc(sizeof *p);
    if (!p) return NULL;
    p->base = malloc(bs * block_count);
    if (!p->base) { free(p); return NULL; }
    p->block_size  = bs;
    p->block_count = block_count;
    p->in_use      = 0;

    /* link all blocks into the free list */
    p->free_head = NULL;
    for (size_t i = 0; i < block_count; i++) {
        void *b = p->base + i * bs;
        /* store free_head pointer in the first bytes of the block */
        memcpy(b, &p->free_head, sizeof(void *));
        p->free_head = b;
    }
    return p;
}

static void pool_destroy(pool_t *p)
{
    if (!p) return;
    free(p->base);
    free(p);
}

static void *pool_alloc(pool_t *p)
{
    if (!p->free_head) return NULL;
    void *b = p->free_head;
    void *next = NULL;
    memcpy(&next, b, sizeof(void *));
    p->free_head = next;
    p->in_use++;
    return b;
}

static void pool_free(pool_t *p, void *b)
{
    if (!b) return;
    memcpy(b, &p->free_head, sizeof(void *));
    p->free_head = b;
    if (p->in_use > 0) p->in_use--;
}

/* ---- demo node ---- */

typedef struct node {
    int          value;
    struct node *next;
} node_t;

/* ---- benchmark ---- */

static double mono(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static int run_bench(int n_nodes, int rounds)
{
    printf("\nbenchmark: pool vs malloc, %d nodes per round, %d rounds\n", n_nodes, rounds);

    /* malloc */
    long sink = 0;
    double t0 = mono();
    for (int r = 0; r < rounds; r++) {
        node_t *head = NULL;
        for (int i = 0; i < n_nodes; i++) {
            node_t *n = malloc(sizeof *n);
            n->value = i; n->next = head; head = n;
        }
        for (node_t *p = head; p; p = p->next) sink += p->value;
        node_t *p = head;
        while (p) { node_t *nx = p->next; free(p); p = nx; }
    }
    double t1 = mono();
    printf("  malloc/free:  %8.4f s  sink=%ld\n", t1 - t0, sink);

    /* pool */
    pool_t *pool = pool_create(sizeof(node_t), (size_t)n_nodes);
    if (!pool) { fputs("oom\n", stderr); return 2; }
    sink = 0;
    t0 = mono();
    for (int r = 0; r < rounds; r++) {
        node_t *head = NULL;
        for (int i = 0; i < n_nodes; i++) {
            node_t *n = pool_alloc(pool);
            n->value = i; n->next = head; head = n;
        }
        for (node_t *p = head; p; p = p->next) sink += p->value;
        node_t *p = head;
        while (p) { node_t *nx = p->next; pool_free(pool, p); p = nx; }
    }
    t1 = mono();
    printf("  pool:         %8.4f s  sink=%ld  (in_use after=%zu)\n",
           t1 - t0, sink, pool->in_use);
    pool_destroy(pool);
    return 0;
}

static int run_selftest(void)
{
    int fails = 0;

    /* basic alloc/free flow */
    pool_t *p = pool_create(sizeof(int), 8);
    if (!p) return 2;
    int *xs[8];
    for (int i = 0; i < 8; i++) {
        xs[i] = pool_alloc(p);
        if (!xs[i]) { fputs("alloc returned NULL\n", stderr); fails++; }
        *xs[i] = i;
    }
    /* pool full */
    if (pool_alloc(p) != NULL) { fputs("pool should be exhausted\n", stderr); fails++; }
    if (p->in_use != 8) { fputs("in_use should be 8\n", stderr); fails++; }

    /* free some, alloc again -> should reuse */
    pool_free(p, xs[3]);
    pool_free(p, xs[5]);
    if (p->in_use != 6) { fputs("in_use should be 6 after 2 frees\n", stderr); fails++; }
    void *r1 = pool_alloc(p);
    void *r2 = pool_alloc(p);
    if (!r1 || !r2) { fputs("realloc returned NULL\n", stderr); fails++; }
    /* the most recently freed comes out first (LIFO) */
    if (r1 != xs[5] || r2 != xs[3]) { fputs("LIFO free-list order broken\n", stderr); fails++; }

    pool_destroy(p);

    /* block size rounding */
    pool_t *p2 = pool_create(1, 4);
    if (p2->block_size < sizeof(void *)) { fputs("block_size too small\n", stderr); fails++; }
    pool_destroy(p2);

    printf("pool selftest: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc == 1) { fputs("usage: pool_alloc --selftest | --bench [N] [rounds]\n", stderr); return 1; }
    if (strcmp(argv[1], "--selftest") == 0) return run_selftest();
    if (strcmp(argv[1], "--bench") == 0) {
        int n      = (argc >= 3) ? atoi(argv[2]) : 1000000;
        int rounds = (argc >= 4) ? atoi(argv[3]) : 5;
        if (n <= 0 || rounds <= 0) { fputs("bad args\n", stderr); return 1; }
        return run_bench(n, rounds);
    }
    fputs("usage: pool_alloc --selftest | --bench [N] [rounds]\n", stderr);
    return 1;
}
