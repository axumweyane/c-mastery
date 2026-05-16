# Lecture 07 — Pointer Maze (swap variations + custom memcpy bench)

## Goal

This is the lecture where pointers stop being magic. We'll write:

1. `swap` **three different ways** — by value (broken), by pointer (works),
   and by macro (a generic ugly hack). Each teaches a different lesson.
2. A small "pointer crossword" of intentional misuses + their fixes.
3. A `memcpy` implementation. **Four** variants of escalating cleverness:
   - `memcpy_byte`: one byte at a time (correctness baseline)
   - `memcpy_word`: 8 bytes at a time when both pointers are aligned
   - `memcpy_libc`: just calls libc's memcpy (compiler often inlines)
   - benchmark them on 1 MB, 16 MB, 256 MB buffers
4. Talk about **why our memcpy is slower than libc's** — and why libc's
   is allowed to be UB-free even when we'd worry about strict-aliasing.

## Recommended viewing

- **Jacob Sorber — "Why pointers are hard"**
  <https://www.youtube.com/watch?v=oLdQoQTLkrk>
- **Jacob Sorber — "Implementing memcpy (and why yours is slow)"**
  <https://www.youtube.com/watch?v=Q83cZL_O8OA>
- **CS50 — Week 4 (memory + pointers)**.

## Files

| File          | Role                                                          |
|---------------|---------------------------------------------------------------|
| `pmaze.c`     | Walks through swap broken→fixed→generic; pointer-crossword    |
| `challenge.c` | `memcpy` benchmark + custom implementations                   |
| `Makefile`    | strict warnings, ASan, valgrind, asm                          |
| `test.sh`     | unit checks; benchmark sanity (correctness)                   |
| `notes.md`    | asm comparison: our memcpy vs `rep movsb` vs libc            |

## Pointer crossword example

```c
int x = 5;
int *p = &x;            // p points at x
int **pp = &p;          // pp points at p
*pp = NULL;             // <- now what does *p do?
```

Spoiler: `*p` now dereferences NULL. The lecture builds up to this.

## Build / test

```bash
make
./test.sh
./challenge --bench       # run the memcpy benchmark
```
