/*
 * kht_str.c — string-keyed open-addressed hash table with Robin Hood probing.
 *
 * Layout:
 *   slots[i].hash  — FNV-1a 64-bit of the key (also "is empty" if 0)
 *   slots[i].key   — strdup'd, owned
 *   slots[i].value — caller-owned void*
 *
 * "Empty" is encoded as hash==0 && key==NULL. The hash 0 case for real
 * keys (vanishingly rare) is mapped to UINT64_MAX so it doesn't alias.
 */

#define _POSIX_C_SOURCE 200809L

#include "../include/kht.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>     /* ssize_t */

typedef struct {
    uint64_t  hash;     /* 0 = empty slot */
    char     *key;
    void     *value;
    uint32_t  dib;      /* distance-from-initial-bucket */
} slot_t;

struct kht_str {
    slot_t  *slots;
    size_t   cap;        /* always power of two */
    size_t   size;
    size_t   max_dib;    /* tracked for stats only */
};

static uint64_t fnv1a64(const char *s)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    while (*s) { h ^= (unsigned char)*s++; h *= 0x100000001b3ULL; }
    if (h == 0) h = 0xFFFFFFFFFFFFFFFFULL;
    return h;
}

static size_t round_up_pow2(size_t x)
{
    if (x < 8) return 8;
    size_t r = 1;
    while (r < x) r <<= 1;
    return r;
}

kht_str *kht_str_new(size_t hint)
{
    kht_str *t = malloc(sizeof *t);
    if (!t) return NULL;
    size_t cap = round_up_pow2(hint < 8 ? 8 : (hint * 4 / 3));
    t->slots = calloc(cap, sizeof *t->slots);
    if (!t->slots) { free(t); return NULL; }
    t->cap = cap;
    t->size = 0;
    t->max_dib = 0;
    return t;
}

void kht_str_free(kht_str *t)
{
    if (!t) return;
    for (size_t i = 0; i < t->cap; i++) free(t->slots[i].key);
    free(t->slots);
    free(t);
}

static int grow(kht_str *t);

/* Robin Hood insertion. On hash collision with a slot whose dib is
 * SMALLER than ours, swap (we're "richer" — give to the poor). */
static int rh_insert(kht_str *t, uint64_t hash, char *key, void *value)
{
    uint64_t mask = t->cap - 1;
    uint64_t i = hash & mask;
    uint32_t dib = 0;
    for (;;) {
        if (t->slots[i].hash == 0) {
            t->slots[i].hash  = hash;
            t->slots[i].key   = key;
            t->slots[i].value = value;
            t->slots[i].dib   = dib;
            if (dib > t->max_dib) t->max_dib = dib;
            t->size++;
            return 1;
        }
        if (t->slots[i].hash == hash && strcmp(t->slots[i].key, key) == 0) {
            /* key already present — update value, free incoming key */
            free(key);
            t->slots[i].value = value;
            return 0;
        }
        if (t->slots[i].dib < dib) {
            /* swap */
            uint64_t  th = t->slots[i].hash;
            char     *tk = t->slots[i].key;
            void     *tv = t->slots[i].value;
            uint32_t  td = t->slots[i].dib;
            t->slots[i].hash  = hash;
            t->slots[i].key   = key;
            t->slots[i].value = value;
            t->slots[i].dib   = dib;
            if (dib > t->max_dib) t->max_dib = dib;
            hash = th; key = tk; value = tv; dib = td;
        }
        i = (i + 1) & mask;
        dib++;
    }
}

static int grow(kht_str *t)
{
    size_t old_cap = t->cap;
    slot_t *old = t->slots;
    size_t new_cap = old_cap * 2;
    slot_t *fresh = calloc(new_cap, sizeof *fresh);
    if (!fresh) return -1;
    t->slots = fresh;
    t->cap = new_cap;
    t->size = 0;
    t->max_dib = 0;
    for (size_t i = 0; i < old_cap; i++) {
        if (old[i].hash != 0) rh_insert(t, old[i].hash, old[i].key, old[i].value);
    }
    free(old);
    return 0;
}

int kht_str_put(kht_str *t, const char *key, void *value)
{
    if (!t || !key) return -1;
    if ((t->size + 1) * 4 > t->cap * 3) {
        if (grow(t) < 0) return -1;
    }
    char *dup = strdup(key);
    if (!dup) return -1;
    return rh_insert(t, fnv1a64(key), dup, value);
}

/* Lookup using the Robin Hood invariant: when we hit a slot whose dib is
 * less than our current probe distance, the key is definitely absent. */
static ssize_t find_slot(const kht_str *t, const char *key)
{
    if (t->size == 0) return -1;
    uint64_t h = fnv1a64(key);
    uint64_t mask = t->cap - 1;
    uint64_t i = h & mask;
    uint32_t dib = 0;
    for (;;) {
        if (t->slots[i].hash == 0) return -1;
        if (t->slots[i].dib < dib)  return -1;
        if (t->slots[i].hash == h && strcmp(t->slots[i].key, key) == 0)
            return (ssize_t)i;
        i = (i + 1) & mask;
        dib++;
    }
}

void *kht_str_get(const kht_str *t, const char *key)
{
    if (!t || !key) return NULL;
    ssize_t i = find_slot(t, key);
    return (i < 0) ? NULL : t->slots[i].value;
}

int kht_str_has(const kht_str *t, const char *key)
{
    if (!t || !key) return 0;
    return find_slot(t, key) >= 0;
}

/* Robin Hood deletion: "back-shift" — keep walking forward, moving each
 * subsequent entry one slot left and decrementing its dib, until we hit
 * an empty slot or a dib of 0. */
int kht_str_del(kht_str *t, const char *key)
{
    if (!t || !key) return 0;
    ssize_t i_signed = find_slot(t, key);
    if (i_signed < 0) return 0;
    size_t i = (size_t)i_signed;
    uint64_t mask = t->cap - 1;
    free(t->slots[i].key);
    t->slots[i].hash  = 0;
    t->slots[i].key   = NULL;
    t->slots[i].value = NULL;
    t->slots[i].dib   = 0;
    for (;;) {
        size_t j = (i + 1) & mask;
        if (t->slots[j].hash == 0 || t->slots[j].dib == 0) break;
        t->slots[i] = t->slots[j];
        t->slots[i].dib--;
        t->slots[j].hash  = 0;
        t->slots[j].key   = NULL;
        t->slots[j].value = NULL;
        t->slots[j].dib   = 0;
        i = j;
    }
    t->size--;
    return 1;
}

size_t kht_str_size(const kht_str *t)         { return t ? t->size : 0; }
size_t kht_str_cap (const kht_str *t)         { return t ? t->cap  : 0; }
double kht_str_load(const kht_str *t)         { return t && t->cap ? (double)t->size / (double)t->cap : 0.0; }
size_t kht_str_max_probe(const kht_str *t)    { return t ? t->max_dib + 1 : 0; }

void kht_str_clear(kht_str *t)
{
    if (!t) return;
    for (size_t i = 0; i < t->cap; i++) {
        free(t->slots[i].key);
        t->slots[i].hash  = 0;
        t->slots[i].key   = NULL;
        t->slots[i].value = NULL;
        t->slots[i].dib   = 0;
    }
    t->size = 0;
    t->max_dib = 0;
}

void kht_str_iter_init(const kht_str *t, kht_str_iter *it)
{
    (void)t;
    it->_i = 0;
}

int kht_str_iter_next(const kht_str *t, kht_str_iter *it, const char **k, void **v)
{
    if (!t || !it) return 0;
    while (it->_i < t->cap) {
        size_t i = it->_i++;
        if (t->slots[i].hash != 0) {
            if (k) *k = t->slots[i].key;
            if (v) *v = t->slots[i].value;
            return 1;
        }
    }
    return 0;
}
