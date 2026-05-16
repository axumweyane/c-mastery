# Lecture 06 — Word Frequency

## Goal

Count how often each word appears in some text, print the top N.

```
$ cat hamlet.txt | ./wordfreq -n 10
the      1095
and       969
to        744
of        675
i         633
a         580
my        508
in        437
you       434
hamlet    386
```

Along the way, learn:

1. **Open-addressed hash tables** (FNV-1a, linear probing) — the right
   primitive for "count things keyed by short strings".
2. **`strdup` / `free` discipline** — every malloc has exactly one free.
3. **Reading bytes vs reading "words"** — what's a "word" anyway? We
   define it as a maximal run of `isalpha` chars, case-folded.
4. **Robust top-N selection** without sorting the whole table.

## Recommended viewing

- **Jacob Sorber — "Hash tables in C from scratch"**
  <https://www.youtube.com/watch?v=eqYpqg6vXEo>
- **CS50 — Week 5 (hash tables, tries)**.

## Files

| File          | Role                                                       |
|---------------|------------------------------------------------------------|
| `wordfreq.c`  | Open-addressed hash + naive sort for top N.                |
| `challenge.c` | **Reservoir-sample** the N most frequent words across a *streamed* input of unknown size, with bounded memory. |
| `Makefile`    | strict warnings, ASan, valgrind, asm                       |
| `test.sh`     | counts, top-N, sanitizer, valgrind                         |
| `notes.md`    | hash table sizing, load factor, what reservoir sampling buys |

## What's "reservoir sampling" here?

Classic reservoir sampling picks N items uniformly at random from a stream
of unknown length. The challenge file adapts the idea: instead of keeping
the **top N by frequency**, we keep a **uniform sample of N distinct words**
seen so far, with the right bias. It's not actually the top-N anymore —
it's a Monte-Carlo approximation, and we demonstrate why it's still useful
when memory is bounded. (And we keep the "real" top-N from `wordfreq.c` to
compare against.)

## Build / test

```bash
make
./test.sh
```

## Usage

```bash
./wordfreq                 # stdin, default top 10
./wordfreq -n 50 hamlet.txt
./wordfreq --no-stopwords  # filter "the / and / of / ..."
./wordfreq -c 5            # require count >= 5 to be printed
```
