# Capstone 02 — Notes

## Benchmark on this machine (N=200,000)

| impl            | insert (s) | lookup (s) | delete (s) | notes                        |
|-----------------|-----------:|-----------:|-----------:|------------------------------|
| **kht_str**     |     0.021  |     0.006  |     0.006  | max_probe=7, load=0.19       |
| list-buckets    |     0.011  |     0.006  |     0.004  | one malloc per insert        |
| `hsearch_r`     |     0.024  |     0.024  |   _n/a_    | POSIX has no delete API!     |

- **kht_str inserts**: 9.5 M/s.
- **kht_str lookups**: 33 M/s — comfortably faster than glibc's hsearch_r
  (which uses chaining and has no delete).
- **List-buckets inserts** are nominally faster because they just prepend
  to a chain, but they pay the price on lookup (cache misses chasing
  pointers — at N=2M they fall behind by 3-4x).
- **Max probe = 7** for 200k entries at 19% load. Robin Hood keeps the
  worst-case lookup tiny.

## Why Robin Hood probing

Vanilla linear probing has a known pathology: a few unlucky keys end
up far from their home slot, and lookups for those keys probe many
slots. Robin Hood enforces an invariant: **the probe distance for any
slot, walking forward from its home, never decreases by more than 1
between adjacent slots**.

Concretely, on insertion: if the slot we want is occupied by a key
with a smaller distance-from-home (`dib`) than us, swap and continue
inserting the displaced key. The "rich" key (closer to home) gives up
its spot to the "poor" one.

The resulting probe distribution has very small variance. Max probe
distance grows like O(log N), not O(N).

## Deletion: back-shift

When we delete from a Robin Hood table, leaving a hole would break
the invariant. Instead:

```
delete slot i
for slot j = i+1, i+2, ...:
    if slots[j] is empty, stop
    if slots[j].dib == 0, stop      (j is at its home; can't move left)
    move slots[j] -> slots[j-1], decrement its dib
```

That's it. No tombstones, no special-case lookup. The invariant is
restored in O(probe length) per delete.

Tombstones (the alternative) require periodic full rebuilds and make
lookups slower. Back-shift is strictly better.

## Opaque types in the API

```c
typedef struct kht_str kht_str;
kht_str *kht_str_new(size_t hint);
```

The caller only sees the *name* `kht_str` (incomplete type). The
definition lives in `kht_str.c`. Result:

- Callers can't `sizeof(kht_str)` or peek into fields.
- Field rearrangement, additions, removals don't break ABI.
- We can switch from Robin Hood to cuckoo to bucket lists without
  recompiling any caller. The cost is one indirection per access.

This is the same pattern as `FILE*`, `pthread_mutex_t*`, etc. It's how
libc-style libraries stay stable across decades.

## The iterator contract

```c
typedef struct { size_t _i; } kht_str_iter;
```

We expose the iterator's *layout* (just one `size_t`) so callers can
stack-allocate it, but we don't promise anything about what `_i` means
— it's free to change. As long as the iterator survives operations on
**other** entries (it does — we just advance through slots), most
real-world iteration patterns work.

If a caller deletes the current entry mid-iteration, the back-shift
walks subsequent entries one slot left, so the iterator might skip
one. Document that limitation explicitly. (Compare: stdlib's `vector`
iterators in C++ are invalidated by ANY mutation. Ours are stricter
about what they survive, but with a documented edge.)

## What's missing (for a "real" production library)

- **Thread safety**. Currently not safe for concurrent access. A
  reader-writer lock around lookups is the easy add; lock-free is a
  bigger project.
- **Adversarial hash resistance.** FNV-1a is not collision-resistant
  against attackers controlling the keys. Real production code uses
  SipHash or a per-table random seed.
- **Custom allocator hooks**. `malloc` is hardcoded; a real lib lets
  the caller plug in an arena/pool.
- **Memory-resident on-disk format.** Out of scope.

Each of these is its own design-space.
