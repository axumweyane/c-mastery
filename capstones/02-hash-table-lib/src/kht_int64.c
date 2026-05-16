/*
 * kht_int64.c — int64-keyed open-addressed hash table.
 *
 * Same Robin Hood algorithm as kht_str.c but simpler since the key is
 * just a number — no malloc/strcmp per slot. Hash is a multiplicative
 * scramble of the key.
 *
 * "Empty" is encoded by a separate `occupied` bit; the key itself can be
 * any int64 value including 0.
 */

#include "../include/kht.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>   /* ssize_t */

typedef struct {
    int64_t   key;
    void     *value;
    uint32_t  dib;
    uint8_t   occupied;
} slot_t;

struct kht_int64 {
    slot_t  *slots;
    size_t   cap;
    size_t   size;
    size_t   max_dib;
};

/* 64-bit Knuth multiplicative hash */
static uint64_t mix64(int64_t k)
{
    uint64_t x = (uint64_t)k * 0x9E3779B97F4A7C15ULL;
    x ^= x >> 32;
    x *= 0x9E3779B97F4A7C15ULL;
    x ^= x >> 32;
    return x;
}

static size_t round_up_pow2(size_t x) { if (x < 8) return 8; size_t r = 1; while (r < x) r <<= 1; return r; }

kht_int64 *kht_int64_new(size_t hint)
{
    kht_int64 *t = malloc(sizeof *t);
    if (!t) return NULL;
    size_t cap = round_up_pow2(hint < 8 ? 8 : hint * 4 / 3);
    t->slots = calloc(cap, sizeof *t->slots);
    if (!t->slots) { free(t); return NULL; }
    t->cap = cap; t->size = 0; t->max_dib = 0;
    return t;
}

void kht_int64_free(kht_int64 *t)
{
    if (!t) return;
    free(t->slots);
    free(t);
}

static int rh_insert(kht_int64 *t, int64_t key, void *value)
{
    uint64_t mask = t->cap - 1;
    uint64_t i = mix64(key) & mask;
    uint32_t dib = 0;
    for (;;) {
        if (!t->slots[i].occupied) {
            t->slots[i].key = key;
            t->slots[i].value = value;
            t->slots[i].dib = dib;
            t->slots[i].occupied = 1;
            if (dib > t->max_dib) t->max_dib = dib;
            t->size++;
            return 1;
        }
        if (t->slots[i].key == key) { t->slots[i].value = value; return 0; }
        if (t->slots[i].dib < dib) {
            int64_t   tk = t->slots[i].key;
            void     *tv = t->slots[i].value;
            uint32_t  td = t->slots[i].dib;
            t->slots[i].key = key;
            t->slots[i].value = value;
            t->slots[i].dib = dib;
            if (dib > t->max_dib) t->max_dib = dib;
            key = tk; value = tv; dib = td;
        }
        i = (i + 1) & mask;
        dib++;
    }
}

static int grow(kht_int64 *t)
{
    slot_t *old = t->slots;
    size_t old_cap = t->cap;
    size_t new_cap = old_cap * 2;
    slot_t *fresh = calloc(new_cap, sizeof *fresh);
    if (!fresh) return -1;
    t->slots = fresh; t->cap = new_cap; t->size = 0; t->max_dib = 0;
    for (size_t i = 0; i < old_cap; i++) if (old[i].occupied) rh_insert(t, old[i].key, old[i].value);
    free(old);
    return 0;
}

int kht_int64_put(kht_int64 *t, int64_t key, void *value)
{
    if (!t) return -1;
    if ((t->size + 1) * 4 > t->cap * 3) if (grow(t) < 0) return -1;
    return rh_insert(t, key, value);
}

static ssize_t find_slot(const kht_int64 *t, int64_t key)
{
    if (t->size == 0) return -1;
    uint64_t mask = t->cap - 1;
    uint64_t i = mix64(key) & mask;
    uint32_t dib = 0;
    for (;;) {
        if (!t->slots[i].occupied) return -1;
        if (t->slots[i].dib < dib)  return -1;
        if (t->slots[i].key == key) return (ssize_t)i;
        i = (i + 1) & mask;
        dib++;
    }
}

void *kht_int64_get(const kht_int64 *t, int64_t key)
{
    if (!t) return NULL;
    ssize_t i = find_slot(t, key);
    return (i < 0) ? NULL : t->slots[i].value;
}

int kht_int64_has(const kht_int64 *t, int64_t key)
{
    return t && find_slot(t, key) >= 0;
}

int kht_int64_del(kht_int64 *t, int64_t key)
{
    if (!t) return 0;
    ssize_t s = find_slot(t, key);
    if (s < 0) return 0;
    size_t i = (size_t)s;
    uint64_t mask = t->cap - 1;
    t->slots[i].occupied = 0;
    for (;;) {
        size_t j = (i + 1) & mask;
        if (!t->slots[j].occupied || t->slots[j].dib == 0) break;
        t->slots[i] = t->slots[j];
        t->slots[i].dib--;
        t->slots[j].occupied = 0;
        i = j;
    }
    t->size--;
    return 1;
}

size_t kht_int64_size(const kht_int64 *t)      { return t ? t->size : 0; }
size_t kht_int64_cap (const kht_int64 *t)      { return t ? t->cap  : 0; }
double kht_int64_load(const kht_int64 *t)      { return t && t->cap ? (double)t->size / (double)t->cap : 0.0; }
size_t kht_int64_max_probe(const kht_int64 *t) { return t ? t->max_dib + 1 : 0; }

void kht_int64_clear(kht_int64 *t)
{
    if (!t) return;
    memset(t->slots, 0, t->cap * sizeof *t->slots);
    t->size = 0; t->max_dib = 0;
}

void kht_int64_iter_init(const kht_int64 *t, kht_int64_iter *it) { (void)t; it->_i = 0; }

int kht_int64_iter_next(const kht_int64 *t, kht_int64_iter *it, int64_t *k, void **v)
{
    if (!t || !it) return 0;
    while (it->_i < t->cap) {
        size_t i = it->_i++;
        if (t->slots[i].occupied) {
            if (k) *k = t->slots[i].key;
            if (v) *v = t->slots[i].value;
            return 1;
        }
    }
    return 0;
}
