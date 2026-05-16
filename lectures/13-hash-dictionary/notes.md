# Lecture 13 — Notes

## Numbers on this box

```
dict: 102485 words from /usr/share/dict/american-english in 10.7 ms
      cap=262144  load=0.391  avg-probe=1.32  max-probe=16
```

- **10 ms** to load 100k entries — that's 10 million keys/sec inserted
  into the hash table, including the FNV-1a hash, the strdup, and the
  linear probe.
- **avg-probe = 1.32**. Out of 102k words, the average lookup probes
  fewer than 2 slots before finding the key. That's because load factor
  is 0.39 (we sized to 256k slots, well above what 102k needs).
- **max-probe = 16**. The worst-case key's hash collided in a way that
  required walking 16 slots. Still a single cache line on modern x86
  (the slot array is contiguous, and 16 * sizeof(char*) = 128 bytes —
  two cache lines).

## Load factor / probe length, intuitively

For open addressing with linear probing the **expected probe length**
is roughly `1 / (1 - α)` where α is load factor:

| α    | E[probes] |
|------|----------:|
| 0.25 | 1.33      |
| 0.50 | 2.00      |
| 0.70 | 3.33      |
| 0.80 | 5.00      |
| 0.90 | 10.00     |
| 0.95 | 20.00     |

So 0.7 is the load factor where a probe is "still cheap"; above 0.9 you
fall off a cliff. That's why our table doubles at 70%.

## Why power-of-two capacity?

`hash & (cap - 1)` is one AND instruction. `hash % cap` is one DIV
instruction, which is 20+ cycles. On modern CPUs the AND is essentially
free. For a hot loop that hashes hundreds of millions of items, that's
a measurable speedup.

The downside: you have to grow by doubling (you can't go from cap=1000
to cap=2000). That's fine — geometric growth amortises to O(N) total
inserts even if the size sequence is 1, 2, 4, 8, ... up to N.

## Damerau-Levenshtein vs plain Levenshtein

Plain Levenshtein counts insertion, deletion, and substitution. For
`qiuck → quick` (i and u swapped), plain Levenshtein returns **2**
(two substitutions). But humans typo by swapping adjacent letters all
the time — it should count as **1 mistake**.

Damerau-Levenshtein adds **transposition of adjacent characters** as
a basic op:

```c
if (a[i-1] == b[j-2] && a[i-2] == b[j-1])
    m = min(m, prev2[j-2] + 1);
```

Now `qiuck → quick = 1`, and "quick" pops to the top of the suggestion
list. Without it, alphabetically-earlier dist-2 candidates like "buck",
"chuck", "dick" crowd out "quick" entirely.

This is the kind of correctness-via-tiny-tweak that distinguishes a
working spell-checker from one that gives nonsense suggestions.

## Pruning candidate set

Even with `O(M*N) ≈ 102000 * 5 = 510k` cell operations per
misspelling, computing DL distance to every dictionary word would be
slow at scale. We prune two ways:

1. **Length pre-filter**: if `|len(word) - len(candidate)| > 2`, skip
   without ever entering the DP.
2. **Early exit inside the DP**: if the minimum value in the current
   row exceeds our running threshold (max of top-K best so far), abort
   that DP — we already know this candidate can't make the top-K.

Together these typically reduce work by 50-100x, putting the
suggestion loop in the few-ms range per misspelling.

## set -e is a footgun

This lecture's `test.sh` originally had `set -euo pipefail` at the
top. Three problems hit at once:

1. `spellcheck` returns nonzero on misspellings — so `out=$(spellcheck
   ...)` trips `set -e`.
2. `set -u` is too aggressive about `${array[@]}` expansion when the
   array is empty in some bash versions.
3. Inner `set +e; ...; set -e` toggles re-enable `set -e` even if the
   top-level was removed.

After two failed iterations chasing phantom hangs, dropping all `set`
directives and tracking pass/fail manually fixed it. **Use `set -e`
when every command in the script is expected to succeed.** When the
script intentionally probes things that fail (like running a checker
that returns 1), explicit `cmd; rc=$?` is the right pattern.
