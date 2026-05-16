/*
 * challenge.c — bounded-memory approximate top-N via a *reservoir* of
 * distinct words, plus a heavy-hitters refinement.
 *
 * Setup:
 *   In wordfreq.c we keep ALL distinct words in a hash table. That's
 *   O(unique-words) memory. For a long stream (e.g. Wikipedia, log files),
 *   that can be gigabytes.
 *
 * Idea here:
 *   1) Maintain a fixed-size reservoir of N "candidate" words with their
 *      observed counts (in a small open-addressed table of capacity 4N).
 *   2) On each incoming word:
 *      a) if it's already a candidate, increment its count.
 *      b) else if there's room, insert it with count=1.
 *      c) else (table full): pick a random "victim" candidate. Decrement
 *         its count; if it drops to 0, replace it with the new word.
 *
 * This is the "Space-Saving" sketch (Metwally, Agrawal, El Abbadi, 2005)
 * with a randomised victim choice instead of "smallest-count" — easier to
 * code, slightly noisier results. For Zipfian distributions (= natural
 * language), the top-K are still recovered reliably for K << N.
 *
 * The challenge: prove to yourself that this works on a real text by
 * comparing its output to wordfreq.c's exact answer.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    char  *key;
    long   count;
} slot_t;

typedef struct {
    slot_t *slots;
    size_t  cap;
    size_t  size;
} reservoir_t;

static uint64_t fnv1a(const char *s)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    while (*s) { h ^= (unsigned char)*s++; h *= 0x100000001b3ULL; }
    return h;
}

/* Find the slot for key, or an empty slot to insert into. */
static slot_t *find_slot(reservoir_t *r, const char *key)
{
    uint64_t mask = (uint64_t)(r->cap - 1);
    uint64_t i = fnv1a(key) & mask;
    while (r->slots[i].key && strcmp(r->slots[i].key, key) != 0) {
        i = (i + 1) & mask;
    }
    return &r->slots[i];
}

/* Re-insert all live entries into a freshly-zeroed buffer of the same cap.
 * Used after we delete a slot, because linear probing leaves "tombstones" that
 * we want to avoid carrying state for. (Cheap: cap is small and bounded.) */
static void rebuild(reservoir_t *r)
{
    slot_t *fresh = calloc(r->cap, sizeof *fresh);
    if (!fresh) return;
    uint64_t mask = (uint64_t)(r->cap - 1);
    for (size_t i = 0; i < r->cap; i++) {
        if (!r->slots[i].key) continue;
        uint64_t j = fnv1a(r->slots[i].key) & mask;
        while (fresh[j].key) j = (j + 1) & mask;
        fresh[j] = r->slots[i];
    }
    free(r->slots);
    r->slots = fresh;
}

static int sample_observe(reservoir_t *r, const char *word, size_t capacity)
{
    slot_t *s = find_slot(r, word);
    if (s->key) { s->count++; return 0; }

    /* not present: try to insert if under capacity */
    if (r->size < capacity) {
        s->key = strdup(word);
        if (!s->key) return -1;
        s->count = 1;
        r->size++;
        return 0;
    }

    /* full — random victim, decrement, and maybe evict */
    /* collect all occupied indices */
    size_t *idx = malloc(r->size * sizeof *idx);
    if (!idx) return -1;
    size_t n = 0;
    for (size_t i = 0; i < r->cap; i++) if (r->slots[i].key) idx[n++] = i;
    if (n == 0) { free(idx); return 0; }
    size_t pick = idx[(unsigned)rand() % n];
    free(idx);
    r->slots[pick].count--;
    if (r->slots[pick].count <= 0) {
        free(r->slots[pick].key);
        r->slots[pick].key = NULL;
        r->size--;
        rebuild(r);
        slot_t *ns = find_slot(r, word);
        ns->key = strdup(word);
        if (!ns->key) return -1;
        ns->count = 1;
        r->size++;
    }
    return 0;
}

/* Same word reader as wordfreq.c. */
static size_t read_word(FILE *in, char *buf, size_t cap)
{
    int c;
    while ((c = fgetc(in)) != EOF && !isalpha((unsigned char)c)) { }
    if (c == EOF) return 0;
    size_t n = 0;
    do {
        if (n + 1 < cap) buf[n++] = (char)tolower((unsigned char)c);
        c = fgetc(in);
    } while (c != EOF && isalpha((unsigned char)c));
    buf[n] = '\0';
    if (c != EOF) ungetc(c, in);
    return n;
}

static int cmp_desc(const void *a, const void *b)
{
    const slot_t *sa = a, *sb = b;
    if (sa->count != sb->count) return (sa->count < sb->count) ? 1 : -1;
    if (!sa->key && !sb->key) return 0;
    if (!sa->key) return 1;
    if (!sb->key) return -1;
    return strcmp(sa->key, sb->key);
}

int main(int argc, char **argv)
{
    int  N = 10;
    size_t capacity = 40;  /* default reservoir = 4*N */
    const char *path = NULL;
    unsigned long seed = (unsigned long)time(NULL);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0) {
            if (i + 1 >= argc) { fputs("usage: -n N\n", stderr); return 1; }
            N = atoi(argv[++i]);
            if (N <= 0 || N > 100000) { fputs("bad N\n", stderr); return 1; }
            capacity = (size_t)N * 4;
        } else if (strcmp(argv[i], "--cap") == 0) {
            if (i + 1 >= argc) { fputs("usage: --cap C\n", stderr); return 1; }
            capacity = (size_t)atoi(argv[++i]);
            if (capacity == 0) { fputs("bad cap\n", stderr); return 1; }
        } else if (strcmp(argv[i], "--seed") == 0) {
            if (i + 1 >= argc) { fputs("usage: --seed S\n", stderr); return 1; }
            seed = strtoul(argv[++i], NULL, 10);
        } else if (path == NULL && argv[i][0] != '-') {
            path = argv[i];
        } else {
            fputs("usage: wordfreq_sample [-n N] [--cap C] [--seed S] [file]\n", stderr);
            return 1;
        }
    }

    /* round capacity up to a power of two ≥ 4 */
    size_t cap_pow2 = 4;
    while (cap_pow2 < capacity * 2) cap_pow2 *= 2;

    srand((unsigned)seed);
    fprintf(stderr, "reservoir: target %zu distinct, slot table %zu, seed %lu\n",
            capacity, cap_pow2, seed);

    FILE *in = stdin;
    if (path) { in = fopen(path, "rb"); if (!in) { perror(path); return 1; } }

    reservoir_t r = { .slots = calloc(cap_pow2, sizeof(slot_t)),
                       .cap   = cap_pow2,
                       .size  = 0 };
    if (!r.slots) { fputs("oom\n", stderr); if (in!=stdin) fclose(in); return 2; }

    char word[256];
    while (read_word(in, word, sizeof word) > 0) {
        if (sample_observe(&r, word, capacity) < 0) {
            fputs("oom\n", stderr);
            for (size_t i=0;i<r.cap;i++) free(r.slots[i].key);
            free(r.slots);
            if (in!=stdin) fclose(in);
            return 2;
        }
    }
    if (in != stdin) fclose(in);

    /* sort surviving entries by count desc */
    slot_t *arr = malloc(r.size * sizeof *arr);
    if (!arr) { for (size_t i=0;i<r.cap;i++) free(r.slots[i].key); free(r.slots); return 2; }
    size_t n = 0;
    for (size_t i = 0; i < r.cap; i++) if (r.slots[i].key) arr[n++] = r.slots[i];
    qsort(arr, n, sizeof *arr, cmp_desc);

    size_t out = ((size_t)N < n) ? (size_t)N : n;
    for (size_t i = 0; i < out; i++)
        printf("%-16s %ld\n", arr[i].key, arr[i].count);

    free(arr);
    for (size_t i = 0; i < r.cap; i++) free(r.slots[i].key);
    free(r.slots);
    return 0;
}
