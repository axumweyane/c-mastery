/*
 * wordfreq.c — count word frequencies in a text stream.
 *
 * Implementation:
 *   - open-addressed hash table (linear probing) keyed by char*
 *   - FNV-1a hash
 *   - case-folded; a "word" is a maximal run of isalpha bytes
 *   - on >75% load, resize to 2x and rehash
 *   - top-N reported via qsort on the table snapshot
 *
 * Build via the lecture Makefile.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- hash table ---- */

typedef struct {
    char    *key;       /* strdup'd, owned by table; NULL = empty slot */
    long     count;
} slot_t;

typedef struct {
    slot_t  *slots;
    size_t   cap;
    size_t   size;
} ht_t;

static uint64_t fnv1a(const char *s)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    while (*s) { h ^= (unsigned char)*s++; h *= 0x100000001b3ULL; }
    return h;
}

static int ht_init(ht_t *t, size_t cap_pow2)
{
    t->slots = calloc(cap_pow2, sizeof *t->slots);
    if (!t->slots) return -1;
    t->cap = cap_pow2;
    t->size = 0;
    return 0;
}

static void ht_free(ht_t *t)
{
    for (size_t i = 0; i < t->cap; i++) free(t->slots[i].key);
    free(t->slots);
    t->slots = NULL;
    t->cap = t->size = 0;
}

/* Returns pointer to the slot for `key`, never NULL. On a miss the slot's
 * key is NULL so the caller can decide to insert. */
static slot_t *ht_find_slot(ht_t *t, const char *key)
{
    uint64_t mask = (uint64_t)(t->cap - 1);
    uint64_t i = fnv1a(key) & mask;
    while (t->slots[i].key && strcmp(t->slots[i].key, key) != 0) {
        i = (i + 1) & mask;
    }
    return &t->slots[i];
}

static int ht_grow(ht_t *t);   /* fwd */

/* Increment count for key. Inserts (with strdup) if absent. */
static int ht_inc(ht_t *t, const char *key)
{
    /* keep load factor under 0.75 */
    if ((t->size + 1) * 4 > t->cap * 3) {
        if (ht_grow(t) < 0) return -1;
    }
    slot_t *s = ht_find_slot(t, key);
    if (s->key == NULL) {
        s->key = strdup(key);
        if (!s->key) return -1;
        s->count = 1;
        t->size++;
    } else {
        s->count++;
    }
    return 0;
}

static int ht_grow(ht_t *t)
{
    size_t newcap = t->cap * 2;
    slot_t *fresh = calloc(newcap, sizeof *fresh);
    if (!fresh) return -1;
    uint64_t mask = (uint64_t)(newcap - 1);
    for (size_t i = 0; i < t->cap; i++) {
        if (!t->slots[i].key) continue;
        uint64_t j = fnv1a(t->slots[i].key) & mask;
        while (fresh[j].key) j = (j + 1) & mask;
        fresh[j] = t->slots[i];
    }
    free(t->slots);
    t->slots = fresh;
    t->cap   = newcap;
    return 0;
}

/* ---- tokenisation ---- */

/* Read one word from `in` into buf (size>1). Returns word length on success,
 * 0 on EOF. Lowercases and stops at any non-alpha byte. */
static size_t read_word(FILE *in, char *buf, size_t cap)
{
    int c;
    /* skip non-letters */
    while ((c = fgetc(in)) != EOF && !isalpha((unsigned char)c)) { /* discard */ }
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

/* ---- stopwords ---- */

static const char *STOPWORDS[] = {
    "a","an","and","as","at","be","but","by","for","from","i","in","is",
    "it","of","on","or","that","the","this","to","was","were","with","you",
    "he","she","they","we","his","her","their","our","my","your","not","are",
    "have","has","had","do","does","did", NULL
};

static int is_stopword(const char *w)
{
    for (size_t i = 0; STOPWORDS[i]; i++)
        if (strcmp(STOPWORDS[i], w) == 0) return 1;
    return 0;
}

/* ---- top N ---- */

static int cmp_slot_by_count_desc(const void *a, const void *b)
{
    const slot_t *sa = a, *sb = b;
    /* primary: count desc */
    if (sa->count != sb->count) return (sa->count < sb->count) ? 1 : -1;
    /* tiebreak: alphabetical asc — stable for tests */
    if (!sa->key && !sb->key) return 0;
    if (!sa->key) return 1;
    if (!sb->key) return -1;
    return strcmp(sa->key, sb->key);
}

static void print_topN(const ht_t *t, int N, long min_count, int filter_stop)
{
    /* Snapshot live entries. */
    slot_t *arr = malloc(t->size * sizeof *arr);
    if (!arr) { fputs("oom\n", stderr); return; }
    size_t n = 0;
    for (size_t i = 0; i < t->cap; i++) {
        if (!t->slots[i].key) continue;
        if (filter_stop && is_stopword(t->slots[i].key)) continue;
        if (t->slots[i].count < min_count) continue;
        arr[n++] = t->slots[i];
    }
    qsort(arr, n, sizeof *arr, cmp_slot_by_count_desc);
    size_t out = (N > 0 && (size_t)N < n) ? (size_t)N : n;
    for (size_t i = 0; i < out; i++) {
        printf("%-16s %ld\n", arr[i].key, arr[i].count);
    }
    free(arr);
}

/* ---- main ---- */

static void usage(FILE *f)
{
    fputs(
        "usage: wordfreq [options] [file]\n"
        "  -n N             print top N (default 10; -1 = all)\n"
        "  -c MIN           only print words with count >= MIN\n"
        "  --no-stopwords   exclude common English stopwords (the, and, ...)\n"
        "  --help\n",
        f);
}

int main(int argc, char **argv)
{
    int  N = 10;
    long min_count = 1;
    int  filter_stop = 0;
    const char *path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0) {
            if (i + 1 >= argc) { usage(stderr); return 1; }
            char *end = NULL;
            long v = strtol(argv[++i], &end, 10);
            if (*end != '\0') { usage(stderr); return 1; }
            if (v < -1 || v > 1000000) { usage(stderr); return 1; }
            N = (int)v;
        } else if (strcmp(argv[i], "-c") == 0) {
            if (i + 1 >= argc) { usage(stderr); return 1; }
            char *end = NULL;
            long v = strtol(argv[++i], &end, 10);
            if (*end != '\0' || v < 0) { usage(stderr); return 1; }
            min_count = v;
        } else if (strcmp(argv[i], "--no-stopwords") == 0) {
            filter_stop = 1;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(stdout); return 0;
        } else if (argv[i][0] == '-') {
            usage(stderr); return 1;
        } else if (path == NULL) {
            path = argv[i];
        } else {
            usage(stderr); return 1;
        }
    }

    FILE *in = stdin;
    if (path) {
        in = fopen(path, "rb");
        if (!in) { perror(path); return 1; }
    }

    ht_t t;
    if (ht_init(&t, 64) < 0) {
        fputs("oom\n", stderr);
        if (in != stdin) fclose(in);
        return 2;
    }

    char word[256];
    while (read_word(in, word, sizeof word) > 0) {
        if (ht_inc(&t, word) < 0) {
            fputs("oom\n", stderr);
            ht_free(&t);
            if (in != stdin) fclose(in);
            return 2;
        }
    }
    if (in != stdin) fclose(in);

    print_topN(&t, N, min_count, filter_stop);
    ht_free(&t);
    return 0;
}
