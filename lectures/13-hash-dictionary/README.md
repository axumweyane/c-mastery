# Lecture 13 — Hash Dictionary (spell checker)

## Goal

Load `/usr/share/dict/american-english` (~104k words on this box) into
a hash table and use it as a **spell checker**:

```
$ echo "the qiuck brown fox jumpz over the lazy dog" | ./spellcheck
MISSPELLED: qiuck
MISSPELLED: jumpz
2 errors out of 9 words
```

We've used hash tables before (lecture 06 word-frequency). This time
the focus is on:

1. **Production-quality hash table design**: load factor, resize policy,
   open addressing with Robin Hood probing, cache-friendly layout.
2. **Loading 100k+ entries fast**: bulk insert path that skips checks.
3. **Reading large files**: `mmap` the wordlist vs `fgets` line-by-line.
4. **Reporting stats**: average probe length, max probe length, load
   factor.

## Recommended viewing

- **Jacob Sorber — "Open addressing vs chaining"**
  <https://www.youtube.com/watch?v=oqEKzfktl_E>
- **Sergey Slotin — "Robin Hood hashing"** (algorithmica.org)
- **CS50 — Week 5 (PSET5 was a spell checker)**.

## Files

| File          | Role                                                    |
|---------------|---------------------------------------------------------|
| `dict.c`      | Hash dictionary library + spell-checker CLI             |
| `challenge.c` | `spellcheck_top` — suggests the **5 closest** dictionary words for each misspelling using Levenshtein distance |
| `Makefile`    | strict warnings, ASan, valgrind, asm                    |
| `test.sh`     | correctness, stats, performance                         |
| `notes.md`    | hash table tuning, why Robin Hood, performance numbers  |

## Usage

```bash
./spellcheck < some-text.txt
./spellcheck --stats < some-text.txt          # print hash table stats too
./spellcheck --dict /path/to/wordlist < ...
./spellcheck_top some-text.txt                # suggestions
```

## Build / test

```bash
make
./test.sh
```
