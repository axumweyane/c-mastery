# Lecture 08 — String Functions From Scratch

## Goal

Reimplement (a subset of) `<string.h>` so you understand what's actually
happening when you call them:

- `my_strlen` — count bytes until `'\0'`.
- `my_strcpy`, `my_strncpy`, `my_strlcpy` — and the difference between
  them. `strncpy` is the **footgun** of C strings; `strlcpy` (BSD) is the
  one you actually want.
- `my_strcmp`, `my_strncmp` — comparison.
- `my_strchr`, `my_strstr` — search.
- `my_strtok_r` — the **reentrant** version. Plain `strtok` is one of the
  worst APIs in C (static state inside the function — not thread safe, not
  re-entrant, not pipelineable).

And the lecture's headline:

- `utf8_strlen` — count **code points** instead of bytes. UTF-8 is
  self-synchronising; we use that.

## Recommended viewing

- **Jacob Sorber — "Why strncpy is bad"** <https://www.youtube.com/watch?v=ouswzG3o2_o>
- **Jacob Sorber — "Tokenising strings in C"** <https://www.youtube.com/watch?v=KZc8B1Xs1Tw>
- **CS50 — Week 5 (strings)**.

## Files

| File          | Role                                                        |
|---------------|-------------------------------------------------------------|
| `strings.c`   | Library of reimplemented `<string.h>` functions + a smoke test that checks every implementation against libc on a fuzz corpus |
| `challenge.c` | `utf8_count` — count code points and graphemes (best-effort) |
| `Makefile`    | strict warnings, ASan, valgrind, asm                        |
| `test.sh`     | acceptance test + fuzz vs libc                              |
| `notes.md`    | strncpy footgun + UTF-8 explainer                           |

## Build / test

```bash
make
./test.sh
```
