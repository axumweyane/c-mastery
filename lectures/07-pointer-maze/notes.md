# Lecture 07 — Notes

## Benchmark on this machine (16 MB, 50 reps)

| variant | seconds | GB/s   |
|---------|--------:|-------:|
| byte    | 0.0550  | 15.25  |
| word    | 0.0412  | 20.34  |
| libc    | 0.0418  | 20.05  |

Notes from the run:
- `byte` is **already** at 15 GB/s. The compiler at `-O2` auto-vectorises
  the simple `while (n--) *d++ = *s++;` loop into SSE/AVX moves. You're
  not as slow as you might fear writing the naive code.
- `word` (8 B at a time) helps a bit because the compiler is now allowed
  to skip "is dst aligned?" checks in the inner loop.
- `libc` is **slightly slower** in this 16 MB test! That's normal: in the
  16 MB range our buffers fit in L3 cache, and the auto-vectorised loop
  is as fast as glibc's hand-tuned IFUNC dispatch. For very small or very
  large copies, libc's specialised paths win.

(Try `./mcpy --bench 256` to leave cache — you'll see `libc` pull ahead.)

## The `restrict` keyword

C99 added `restrict` to let you tell the compiler "this pointer is the
only path through which the underlying memory will be accessed during
this function". The standard `memcpy` is declared `restrict` on both
arguments, which is why overlapping copies are **undefined behaviour** —
use `memmove` instead.

```c
void *memcpy(void *restrict dst, const void *restrict src, size_t n);
```

Our implementation honours the same contract. ASan can't catch overlap
without `-fsanitize=address`'s special-cases, but UBSan with
`-fsanitize=undefined,alignment` will catch alignment violations if you
cheat on the `uint64_t *` casts.

## The strict-aliasing trap

You can't just do:

```c
*(uint64_t *)d = *(const uint64_t *)s;   // possibly UB!
```

If the *actual* type of the underlying memory is `unsigned char[]`, the
read-via-`uint64_t*` is fine (char-type aliases anything), but you must
satisfy the alignment requirement of `uint64_t` (8). That's why our
`memcpy_word` aligns `d` first.

Modern glibc's memcpy uses `__builtin_memcpy` under the hood, which is
the standards-blessed way to bypass strict aliasing.

## The `SWAP` macro trick

```c
#define SWAP(a, b) do {                                          \
    char _tmp[sizeof (a) == sizeof (b) ? (long)sizeof (a) : -1]; \
    memcpy(_tmp,  &(a), sizeof (a));                             \
    memcpy(&(a),  &(b), sizeof (a));                             \
    memcpy(&(b), _tmp,  sizeof (a));                             \
} while (0)
```

Two things to admire:

- The `: -1` causes **compile-time** failure if `sizeof a != sizeof b`.
  C requires array sizes >= 0; `-1` is rejected by the compiler.
- `memcpy` reads/writes type-erased bytes, so it works for any type:
  `int`, `double`, `char*`, even small structs.

The `do { ... } while (0)` wrapper is the canonical trick to make a
multi-statement macro usable inside an `if` without braces:

```c
if (cond) SWAP(a, b);   // works (no dangling else)
```

## Why pointer-to-pointer matters

```c
int x = 5;
int *p = &x;
int **pp = &p;
*pp = NULL;   // writes through pp; p becomes NULL
```

Reading the code as "where does each assignment write?":

- `int *p = &x;`   →  `p` ← address of x
- `int **pp = &p;` → `pp` ← address of p
- `*pp = NULL;`    → `*(address of p) = NULL`, i.e. `p` ← NULL

Linked lists exploit this trick: `node **link = &head;` lets you write
through `*link` to the prev-pointer of whatever node you're at, which is
what makes "splice into a singly linked list" a 3-line operation.

## Compiler escape hatches

`__builtin_assume_aligned(p, 8)` tells GCC "this pointer is 8-byte
aligned, optimise as if". Try it on `memcpy_word` and watch the prologue
shrink.

Strict-aliasing-safe alternative to the `uint64_t *` cast:
```c
uint64_t v;
__builtin_memcpy(&v, s, 8);   // <- this DOES vectorise, is UB-free
__builtin_memcpy(d, &v, 8);
```

The compiler treats `__builtin_memcpy` as a hint, not a function call,
and frequently lowers it to one `mov`.
