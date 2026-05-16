/*
 * kht.h — opaque-pointer hash table API.
 *
 * Two flavors:
 *   kht_str   — string keys
 *   kht_int64 — 64-bit integer keys
 */

#ifndef KHT_H
#define KHT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KHT_VERSION_MAJOR 1
#define KHT_VERSION_MINOR 0
#define KHT_VERSION_PATCH 0

/* ------------------------ string-keyed ------------------------ */

typedef struct kht_str kht_str;

kht_str *kht_str_new(size_t hint);
void     kht_str_free(kht_str *t);

/* Returns 1 if a new entry was inserted, 0 if an existing key was updated,
 * -1 on OOM. */
int      kht_str_put(kht_str *t, const char *key, void *value);

/* Returns the stored value, or NULL if absent. (NULL values are
 * indistinguishable from "absent" — use kht_str_has if you need that.) */
void    *kht_str_get(const kht_str *t, const char *key);

int      kht_str_has(const kht_str *t, const char *key);

/* Returns 1 if deleted, 0 if absent. */
int      kht_str_del(kht_str *t, const char *key);

size_t   kht_str_size(const kht_str *t);
size_t   kht_str_cap (const kht_str *t);
double   kht_str_load(const kht_str *t);
size_t   kht_str_max_probe(const kht_str *t);

void     kht_str_clear(kht_str *t);

/* Iteration. The iterator stays valid across insertions/deletions of OTHER
 * entries but not the current one; this matches the cost-model of most
 * hash-iteration use cases. */
typedef struct { size_t _i; } kht_str_iter;
void     kht_str_iter_init(const kht_str *t, kht_str_iter *it);
int      kht_str_iter_next(const kht_str *t, kht_str_iter *it,
                           const char **k_out, void **v_out);

/* ------------------------ int64-keyed ------------------------ */

typedef struct kht_int64 kht_int64;

kht_int64 *kht_int64_new(size_t hint);
void       kht_int64_free(kht_int64 *t);

int       kht_int64_put(kht_int64 *t, int64_t key, void *value);
void     *kht_int64_get(const kht_int64 *t, int64_t key);
int       kht_int64_has(const kht_int64 *t, int64_t key);
int       kht_int64_del(kht_int64 *t, int64_t key);

size_t    kht_int64_size(const kht_int64 *t);
size_t    kht_int64_cap (const kht_int64 *t);
double    kht_int64_load(const kht_int64 *t);
size_t    kht_int64_max_probe(const kht_int64 *t);

void      kht_int64_clear(kht_int64 *t);

typedef struct { size_t _i; } kht_int64_iter;
void      kht_int64_iter_init(const kht_int64 *t, kht_int64_iter *it);
int       kht_int64_iter_next(const kht_int64 *t, kht_int64_iter *it,
                              int64_t *k_out, void **v_out);

#ifdef __cplusplus
}
#endif

#endif /* KHT_H */
