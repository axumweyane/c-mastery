# Lecture 09 — Bump Allocator (arena + free-list)

## Goal

Build the two allocators that most C programs *should* be using instead
of calling `malloc` for everything:

1. **Bump (arena) allocator** — `alloc(n)` is just `p = top; top += n;`.
   Frees nothing. Reset the whole arena in one stroke. ~10 lines of code,
   10× faster than `malloc` for short-lived hot loops.

2. **Free-list pool allocator** — fixed-size blocks, a linked list of
   free blocks. `alloc()` pops the head, `free()` pushes it back. Great
   for many small same-sized objects (linked-list nodes, AST nodes, hash
   slots).

The lecture's headline benchmark: parse a 1 MB JSON-ish stream into a
tree of nodes, comparing **malloc/free per node** vs **bump arena**.

## Recommended viewing

- **Jacob Sorber — "Custom memory allocators"**
  <https://www.youtube.com/watch?v=cwk0DKzCv7w>
- **Andrew Kelley — "A practical guide to applying data-oriented design"**
  (Zig-but-applies-everywhere)
- **CS50 — Week 4 (memory)**.

## Files

| File             | Role                                                |
|------------------|-----------------------------------------------------|
| `bump_alloc.c`   | Arena library + AST-node parsing demo + benchmark   |
| `challenge.c`    | Free-list pool allocator with same demo, side-by-side |
| `Makefile`       | strict warnings, ASan, valgrind, asm                |
| `test.sh`        | unit + benchmark sanity                             |
| `notes.md`       | alignment math, asm of the hot path                 |

## Build / test

```bash
make
./test.sh
./bump_alloc --bench
./pool_alloc --bench
```

## Why this matters

For workloads where you allocate a million tiny things and free them all
together (parsers, request handlers, simulations), `malloc`'s per-call
overhead dominates. A bump allocator turns the hot path into 2-3
instructions. That's why most language runtimes (Lua, Python, V8)
contain their own custom allocators internally.
