# Capstone 04 — `libkmalloc`: malloc from scratch

## Goal

Implement `malloc(3)`, `free(3)`, `calloc(3)`, `realloc(3)` from the
ground up. The result is a `.so` you can `LD_PRELOAD` into any
dynamically-linked binary to replace glibc's allocator.

This is the textbook **K&R allocator** with modern touches:

1. **Multiple size classes** — a free-list bin per size class for
   small allocations (≤4 KB).
2. **mmap for large** — anything >4 KB goes through `mmap` directly,
   bypassing the heap.
3. **Header-per-block** with size + a small flag word (used / free).
4. **First-fit** within a bin, with **immediate coalescing** of
   adjacent free blocks.
5. **Thread safety** — a small per-arena mutex (one arena here; real
   allocators have per-CPU arenas).
6. **`LD_PRELOAD`-clean** — works alongside libc, doesn't recurse
   into itself, doesn't trip on `malloc` inside `dlsym` or libpthread.

## What we don't do

- **NUMA awareness**, **per-CPU caches** — that's tcmalloc / jemalloc.
- **Realloc-in-place** when the next block is free — easy add, but
  the test suite doesn't require it.
- **`memalign`/`posix_memalign`** — left as exercise.
- **Mass deallocation primitives** (`malloc_trim`, etc.).

If you want a *real* drop-in allocator, link against jemalloc or
mimalloc. `libkmalloc` is for learning.

## Files

```
src/kmalloc.c       the allocator
tests/test_kmalloc.c   correctness tests linked against the static lib
bench/bench.c       small allocator benchmark (vs glibc)
Makefile
test.sh             unit tests, then LD_PRELOAD into /bin/ls and a
                    larger workload to prove it works
notes.md
```

## How to use as `LD_PRELOAD`

```bash
make
LD_PRELOAD=$PWD/libkmalloc.so ls /tmp
LD_PRELOAD=$PWD/libkmalloc.so python3 -c "print([i*2 for i in range(100)])"
```

## Recommended viewing

- **CSAPP Chapter 9.9** — "Dynamic Memory Allocation" (Bryant & O'Hallaron)
- **Jacob Sorber — "Implementing your own malloc"**
- **The K&R Chapter 8.7** (the original 30-line malloc!)

## Build / test

```bash
make
./test.sh
```
