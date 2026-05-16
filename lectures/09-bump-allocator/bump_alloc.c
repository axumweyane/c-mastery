/*
 * bump_alloc.c — a simple arena ("bump") allocator + a microbenchmark
 * against malloc/free on a workload of 1 million 32-byte node allocations.
 *
 * Arena API:
 *   arena_create(cap)    allocate a chunk of `cap` bytes
 *   arena_alloc(a, n, align)   bump-allocate n bytes with alignment
 *   arena_reset(a)       reset top to 0, all allocations invalid
 *   arena_destroy(a)     free the underlying chunk
 *
 * Crucially:
 *   - There is no per-allocation free.
 *   - Lifetimes are bound to the arena, not the individual call.
 *   - This is fine for short-lived "scratch" memory: parsers, request
 *     handlers, simulation ticks.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- arena ---- */

typedef struct {
    unsigned char *base;
    size_t         cap;
    size_t         top;
    size_t         high_water;
} arena_t;

static arena_t *arena_create(size_t cap)
{
    arena_t *a = malloc(sizeof *a);
    if (!a) return NULL;
    a->base = malloc(cap);
    if (!a->base) { free(a); return NULL; }
    a->cap = cap;
    a->top = 0;
    a->high_water = 0;
    return a;
}

static void arena_destroy(arena_t *a)
{
    if (!a) return;
    free(a->base);
    free(a);
}

static void arena_reset(arena_t *a)
{
    a->top = 0;
}

/* Round `x` up to the next multiple of `align`. align must be power of 2. */
static size_t align_up(size_t x, size_t align)
{
    return (x + align - 1) & ~(align - 1);
}

static void *arena_alloc(arena_t *a, size_t n, size_t align)
{
    size_t start = align_up(a->top, align);
    if (start + n > a->cap) return NULL;
    void *p = a->base + start;
    a->top = start + n;
    if (a->top > a->high_water) a->high_water = a->top;
    return p;
}

/* ---- demo: AST-like node tree built into an arena ---- */

typedef struct ast_node {
    int               kind;
    int               value;
    struct ast_node  *left;
    struct ast_node  *right;
} ast_node_t;

static ast_node_t *make_node(arena_t *a, int kind, int value)
{
    ast_node_t *n = arena_alloc(a, sizeof *n, _Alignof(ast_node_t));
    if (!n) return NULL;
    n->kind = kind;
    n->value = value;
    n->left = n->right = NULL;
    return n;
}

/* Build a balanced binary tree of `count` nodes. */
static ast_node_t *build_tree_arena(arena_t *a, int count)
{
    if (count <= 0) return NULL;
    ast_node_t *root = make_node(a, 1, count);
    if (!root) return NULL;
    int half = count / 2;
    root->left  = build_tree_arena(a, half);
    root->right = build_tree_arena(a, count - half - 1);
    return root;
}

/* malloc/free version for comparison. */
static ast_node_t *build_tree_malloc(int count)
{
    if (count <= 0) return NULL;
    ast_node_t *root = malloc(sizeof *root);
    if (!root) return NULL;
    root->kind = 1; root->value = count;
    int half = count / 2;
    root->left  = build_tree_malloc(half);
    root->right = build_tree_malloc(count - half - 1);
    return root;
}

static void free_tree_malloc(ast_node_t *r)
{
    if (!r) return;
    free_tree_malloc(r->left);
    free_tree_malloc(r->right);
    free(r);
}

static long sum_tree(const ast_node_t *r)
{
    if (!r) return 0;
    return r->value + sum_tree(r->left) + sum_tree(r->right);
}

/* ---- benchmark ---- */

static double mono_seconds(void)
{
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int run_bench(int n_nodes, int rounds)
{
    printf("\nbenchmark: %d nodes per round, %d rounds\n", n_nodes, rounds);

    /* malloc/free version */
    long sink = 0;
    double t0 = mono_seconds();
    for (int r = 0; r < rounds; r++) {
        ast_node_t *t = build_tree_malloc(n_nodes);
        sink += sum_tree(t);
        free_tree_malloc(t);
    }
    double t1 = mono_seconds();
    printf("  malloc/free:  %8.4f s   sink=%ld\n", t1 - t0, sink);

    /* arena version */
    arena_t *a = arena_create((size_t)n_nodes * sizeof(ast_node_t) + 4096);
    if (!a) { fputs("oom\n", stderr); return 2; }
    sink = 0;
    t0 = mono_seconds();
    for (int r = 0; r < rounds; r++) {
        arena_reset(a);
        ast_node_t *t = build_tree_arena(a, n_nodes);
        sink += sum_tree(t);
        /* no per-tree free -- arena_reset is the entire deallocation */
    }
    t1 = mono_seconds();
    printf("  arena:        %8.4f s   sink=%ld  (high water %zu B)\n",
           t1 - t0, sink, a->high_water);
    arena_destroy(a);
    return 0;
}

/* ---- unit tests ---- */

static int run_selftest(void)
{
    int fails = 0;
    arena_t *a = arena_create(1024);
    if (!a) return 2;

    /* basic alloc + alignment */
    void *p1 = arena_alloc(a, 7, 1);
    void *p2 = arena_alloc(a, 8, 8);
    void *p3 = arena_alloc(a, 16, 16);
    if (!p1 || !p2 || !p3) { fputs("alloc returned NULL\n", stderr); fails++; }
    if (((uintptr_t)p2 & 7u) != 0) { fputs("p2 not 8-aligned\n", stderr); fails++; }
    if (((uintptr_t)p3 & 15u) != 0) { fputs("p3 not 16-aligned\n", stderr); fails++; }

    /* exhaustion */
    void *big = arena_alloc(a, 100000, 1);
    if (big != NULL) { fputs("arena should be exhausted\n", stderr); fails++; }

    /* reset */
    size_t hw = a->high_water;
    arena_reset(a);
    void *p4 = arena_alloc(a, 32, 1);
    if (!p4) { fputs("alloc after reset failed\n", stderr); fails++; }
    if (a->top > hw) { fputs("top exceeded high_water after reset+small alloc\n", stderr); fails++; }

    /* zero-size */
    void *p5 = arena_alloc(a, 0, 1);
    if (p5 == NULL) { fputs("zero-size alloc returned NULL\n", stderr); fails++; }

    arena_destroy(a);

    /* tree integrity */
    arena_t *a2 = arena_create(1 << 20);
    ast_node_t *t = build_tree_arena(a2, 1000);
    if (sum_tree(t) <= 0) { fputs("tree sum looks wrong\n", stderr); fails++; }
    arena_destroy(a2);

    printf("arena selftest: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc == 1) { fputs("usage: bump_alloc --selftest | --bench [N] [rounds]\n", stderr); return 1; }
    if (strcmp(argv[1], "--selftest") == 0) return run_selftest();
    if (strcmp(argv[1], "--bench") == 0) {
        int n      = (argc >= 3) ? atoi(argv[2]) : 1000000;
        int rounds = (argc >= 4) ? atoi(argv[3]) : 5;
        if (n <= 0 || rounds <= 0) { fputs("bad args\n", stderr); return 1; }
        return run_bench(n, rounds);
    }
    fputs("usage: bump_alloc --selftest | --bench [N] [rounds]\n", stderr);
    return 1;
}
