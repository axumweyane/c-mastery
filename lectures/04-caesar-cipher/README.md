# Lecture 04 — Caesar Cipher (with auto-break via frequency analysis)

## Goal

1. Implement the simplest substitution cipher in history.
2. Then **break it without the key**, using English letter frequencies and
   chi-squared scoring — the classic "introduction to cryptanalysis".
3. Get comfortable with `unsigned char`, `tolower`/`toupper`, and **modular
   arithmetic on character codes**.

## What "Caesar cipher" means

Each letter is shifted by a fixed key `k ∈ [0, 25]`. Non-letters pass
through. Case is preserved.

```
plaintext   : "Et tu, Brute?"
key         : 3
ciphertext  : "Hw wx, Euxwh?"
```

To **decrypt** with the key, shift by `26 - k`.

To **break without the key**, try all 25 non-trivial shifts and pick the
one whose letter distribution best matches English. We use **chi-squared**
against the standard English frequency table:

```
χ² = Σ ( (observed_i - expected_i)² / expected_i )
```

The shift with the smallest χ² wins.

## Recommended viewing

- **CS50 — Week 2** (the original PSET2 was literally Caesar cipher)
- **Computerphile — "Caesar Cipher"** <https://www.youtube.com/watch?v=sMOZf4GN3oc>
- **Jacob Sorber — "Reading files in C"** (the `freopen`/`fgetc` patterns we use)

## Files

| File          | Role                                                    |
|---------------|---------------------------------------------------------|
| `caesar.c`    | `caesar -e/-d -k N` reads stdin/file, writes stdout      |
| `challenge.c` | `caesar_break` — given ciphertext, prints the best key + plaintext using χ² |
| `Makefile`    | strict warnings, ASan, valgrind, asm                     |
| `test.sh`     | ~25 checks: encrypt/decrypt roundtrip, edge cases, break |
| `notes.md`    | asm observations + chi-squared explainer                 |

## Usage

```bash
# Encrypt
echo "Hello, World!" | ./caesar -e -k 3
# -> Khoor, Zruog!

# Decrypt
echo "Khoor, Zruog!" | ./caesar -d -k 3
# -> Hello, World!

# Auto-break (no key needed!)
echo "Wkh txlfn eurzq ira mxpsv ryhu wkh odcb grj." | ./caesar_break
# best key: 3
# The quick brown fox jumps over the lazy dog.
```

## Build / test

```bash
make
./test.sh
```
