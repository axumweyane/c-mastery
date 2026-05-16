# Capstone 02 — `libkht`: a production hash-table library

## Goal

Build a small but **production-quality** hash table library:

- **Opaque pointer API** — callers never see internal layout. Lets you
  rewrite the implementation later without breaking ABI.
- **Generic over key/value**. Two flavors:
  - `kht_str` — string keys (most common case)
  - `kht_int64` — fixed-size integer keys (faster path)
- **Open addressing**, **Robin Hood probing**, **0.75 load factor**.
- **Iterators** that survive insertions/deletions of the *current* slot.
- **Bulk-clear** without freeing the table.
- **Stable v1 ABI** in `include/kht.h`.
- Header-only-friendly: bumping macros lets you build it inline.
- **Benchmark suite** (`bench/`) that compares against:
  - GNU `<search.h>` `hsearch_r` (POSIX)
  - A naive linked-list-of-buckets implementation

## What "Robin Hood probing" buys you

In plain linear probing, "unlucky" keys end up far from their home slot,
while "lucky" keys sit on top of newcomers. Lookups for unlucky keys
cost O(N) in the worst case even at moderate load.

Robin Hood: when inserting, if you find a slot occupied by a key whose
probe distance is *less* than yours, **swap with it**. The poor key
gets to stay near home; the rich key has to keep looking. This
flattens the worst-case lookup cost dramatically — max probe stays
close to log(N) even at 0.9 load.

We use:
- 64-bit FNV-1a for string keys
- 64-bit multiplicative hash (Knuth) for int64 keys
- A small `dib` (distance-from-initial-bucket) per slot for Robin Hood

## What ships

```
include/kht.h           public API — opaque types only
src/kht_str.c           string-keyed hash table
src/kht_int64.c         int64-keyed hash table
tests/test_kht.c        ~50 assertions, fuzz vs std::map (no — vs hsearch)
bench/bench.c           insert / lookup / delete benchmark
Makefile                static + shared lib, tests, bench, install
test.sh                 build, install, link example, bench sanity
notes.md
```

## API sketch

```c
typedef struct kht_str kht_str;

kht_str *kht_str_new(size_t hint);                /* hint = expected entries */
void     kht_str_free(kht_str *);

int      kht_str_put(kht_str *, const char *k, void *v);  /* 1 inserted, 0 updated, -1 oom */
void    *kht_str_get(const kht_str *, const char *k);     /* NULL if absent */
int      kht_str_del(kht_str *, const char *k);           /* 1 deleted, 0 absent */

size_t   kht_str_size(const kht_str *);
size_t   kht_str_cap (const kht_str *);
double   kht_str_load(const kht_str *);

/* Iteration: cursor is opaque. */
typedef struct kht_str_iter { /* opaque-ish */ size_t _i; } kht_str_iter;

void  kht_str_iter_init(const kht_str *, kht_str_iter *);
int   kht_str_iter_next(const kht_str *, kht_str_iter *, const char **k, void **v);

void  kht_str_clear(kht_str *);                  /* size -> 0, cap unchanged */
```

## Build / test / bench

```bash
make
make test
make bench
./test.sh
```
