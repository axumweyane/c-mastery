# Lecture 11 — BMP Reader/Writer (with mmap variant)

## Goal

Implement a BMP-24bpp reader/writer from the ground up. Apply three
classic image filters (grayscale, vertical flip, brightness). Then do
the same job with `mmap` and feel the speedup.

## Why BMP?

- **No compression.** Each pixel is 3 bytes (BGR), bottom-up. You can
  read the file format from a single Wikipedia page.
- **No external library required.** No libpng, no libjpeg.
- **A great excuse to talk about**: file headers, struct packing,
  endianness, row padding, `fseek`, `mmap`.

## Files

| File            | Role                                                      |
|-----------------|-----------------------------------------------------------|
| `bmp.c`         | Stream-based BMP read/write + filters                     |
| `challenge.c`   | `bmp_mmap` — does the same job via `mmap` (no I/O)        |
| `Makefile`      | strict warnings, ASan, valgrind, asm                      |
| `test.sh`       | round-trip, filter correctness, mmap vs stream            |
| `notes.md`      | struct packing, padding bytes, BGR vs RGB, mmap benefits  |

## Recommended viewing

- **Jacob Sorber — "How to manipulate files in C (with mmap)"**
  <https://www.youtube.com/watch?v=m7E9piHcfr4>
- **CS50 — Week 4 (PSET4 was image filters in C)**.

## CLI

```bash
./bmp grayscale in.bmp out.bmp
./bmp flip      in.bmp out.bmp     # vertical flip
./bmp bright    in.bmp out.bmp +30 # add 30 to each channel, saturating
./bmp invert    in.bmp out.bmp     # 255 - channel

./bmp_mmap grayscale in.bmp out.bmp
```

Generate a tiny test image:

```bash
./bmp_make_pattern test.bmp 64 64    # writes a 64x64 pattern
```

## Build / test

```bash
make
./test.sh
```
