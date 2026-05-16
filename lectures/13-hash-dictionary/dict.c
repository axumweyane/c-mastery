/*
 * dict.c — spell-checker built on an open-addressed hash dictionary.
 *
 * Dictionary structure: open addressing with linear probing, FNV-1a 64-bit
 * hashing, 0.7 load-factor cap, power-of-two capacity.
 *
 * Strings are interned: we strdup once when first inserted, the table
 * stores the pointer. Lookups don't allocate.
 *
 * CLI:
 *   spellcheck [--dict /path] [--stats] < text
 *
 * Exit: 0 if no misspellings, 1 if any.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- dict ---- */

typedef struct {
    char       **slots;       /* NULL = empty; otherwise pointer to interned string */
    size_t       cap;         /* power of two */
    size_t       size;
} dict_t;

static uint64_t fnv1a64(const char *s)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    while (*s) { h ^= (unsigned char)*s++; h *= 0x100000001b3ULL; }
    return h;
}

static int dict_init(dict_t *d, size_t cap_pow2)
{
    d->slots = calloc(cap_pow2, sizeof *d->slots);
    if (!d->slots) return -1;
    d->cap = cap_pow2; d->size = 0;
    return 0;
}

static void dict_free(dict_t *d)
{
    for (size_t i = 0; i < d->cap; i++) free(d->slots[i]);
    free(d->slots);
    d->slots = NULL; d->cap = d->size = 0;
}

/* Returns 1 if word in dict (case-folded), 0 if not. */
static int dict_lookup(const dict_t *d, const char *word)
{
    uint64_t mask = d->cap - 1;
    uint64_t i = fnv1a64(word) & mask;
    /* Linear probing. NULL slot = absent. */
    while (d->slots[i]) {
        if (strcmp(d->slots[i], word) == 0) return 1;
        i = (i + 1) & mask;
    }
    return 0;
}

static int dict_grow(dict_t *d);

static int dict_insert(dict_t *d, const char *word)
{
    if ((d->size + 1) * 10 > d->cap * 7) {
        if (dict_grow(d) < 0) return -1;
    }
    uint64_t mask = d->cap - 1;
    uint64_t i = fnv1a64(word) & mask;
    while (d->slots[i]) {
        if (strcmp(d->slots[i], word) == 0) return 0;
        i = (i + 1) & mask;
    }
    d->slots[i] = strdup(word);
    if (!d->slots[i]) return -1;
    d->size++;
    return 0;
}

static int dict_grow(dict_t *d)
{
    size_t ncap = d->cap * 2;
    char **fresh = calloc(ncap, sizeof *fresh);
    if (!fresh) return -1;
    uint64_t mask = ncap - 1;
    for (size_t i = 0; i < d->cap; i++) {
        if (!d->slots[i]) continue;
        uint64_t j = fnv1a64(d->slots[i]) & mask;
        while (fresh[j]) j = (j + 1) & mask;
        fresh[j] = d->slots[i];
    }
    free(d->slots);
    d->slots = fresh;
    d->cap   = ncap;
    return 0;
}

/* Loads a wordlist (one per line). Lowercases. Strips trailing apostrophe-s. */
static int dict_load(dict_t *d, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return -1; }
    char buf[256];
    while (fgets(buf, sizeof buf, f)) {
        size_t L = strlen(buf);
        while (L > 0 && (buf[L-1] == '\n' || buf[L-1] == '\r')) buf[--L] = '\0';
        if (L == 0) continue;
        for (size_t i = 0; i < L; i++) buf[i] = (char)tolower((unsigned char)buf[i]);
        if (dict_insert(d, buf) < 0) { fclose(f); return -1; }
    }
    fclose(f);
    return 0;
}

/* ---- stats ---- */

static void dict_stats(const dict_t *d, double *load, double *avg_probe, size_t *max_probe)
{
    *load = (double)d->size / (double)d->cap;
    *avg_probe = 0.0;
    *max_probe = 0;
    size_t total = 0;
    uint64_t mask = d->cap - 1;
    for (size_t i = 0; i < d->cap; i++) {
        if (!d->slots[i]) continue;
        uint64_t home = fnv1a64(d->slots[i]) & mask;
        size_t probe = (i >= home) ? (i - home) : (i + d->cap - home);
        total += probe + 1;
        if (probe + 1 > *max_probe) *max_probe = probe + 1;
    }
    if (d->size > 0) *avg_probe = (double)total / (double)d->size;
}

/* ---- spell-checker ---- */

/* Read one word from stdin (lowercased, alpha only). Returns length or 0 on EOF. */
static size_t read_word(FILE *in, char *buf, size_t cap)
{
    int c;
    while ((c = fgetc(in)) != EOF && !isalpha((unsigned char)c)) { }
    if (c == EOF) return 0;
    size_t n = 0;
    do {
        if (n + 1 < cap) buf[n++] = (char)tolower((unsigned char)c);
        c = fgetc(in);
    } while (c != EOF && (isalpha((unsigned char)c) || c == '\''));
    buf[n] = '\0';
    return n;
}

static const char *guess_dict_path(void)
{
    static const char *candidates[] = {
        "/usr/share/dict/american-english",
        "/usr/share/dict/words",
        "/usr/share/dict/cracklib-small",
        NULL
    };
    for (size_t i = 0; candidates[i]; i++) {
        FILE *f = fopen(candidates[i], "rb");
        if (f) { fclose(f); return candidates[i]; }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    const char *dict_path = NULL;
    int show_stats = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--dict") == 0) {
            if (i + 1 >= argc) { fputs("usage: --dict <path>\n", stderr); return 1; }
            dict_path = argv[++i];
        } else if (strcmp(argv[i], "--stats") == 0) {
            show_stats = 1;
        } else {
            fputs("usage: spellcheck [--dict path] [--stats] < text\n", stderr);
            return 1;
        }
    }

    if (!dict_path) dict_path = guess_dict_path();
    if (!dict_path) { fputs("no system dictionary found; pass --dict\n", stderr); return 1; }

    dict_t d;
    if (dict_init(&d, 1 << 17) < 0) { fputs("oom\n", stderr); return 2; }

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (dict_load(&d, dict_path) < 0) { dict_free(&d); return 2; }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double load_ms = ((double)(t1.tv_sec - t0.tv_sec) * 1000.0) +
                     ((double)(t1.tv_nsec - t0.tv_nsec) / 1e6);

    if (show_stats) {
        double load, avg; size_t mx;
        dict_stats(&d, &load, &avg, &mx);
        fprintf(stderr, "dict: %zu words from %s in %.1f ms\n", d.size, dict_path, load_ms);
        fprintf(stderr, "      cap=%zu  load=%.3f  avg-probe=%.2f  max-probe=%zu\n",
                d.cap, load, avg, mx);
    }

    long total = 0, bad = 0;
    char word[128];
    while (read_word(stdin, word, sizeof word) > 0) {
        total++;
        if (!dict_lookup(&d, word)) {
            bad++;
            fprintf(stdout, "MISSPELLED: %s\n", word);
        }
    }
    fprintf(stderr, "%ld errors out of %ld words\n", bad, total);

    dict_free(&d);
    return bad == 0 ? 0 : 1;
}
