# Lecture 04 — Notes

## The `unsigned char` rule

`char` in C is one of those landmines you really do step on:

> If `char` is signed and you read a byte `0xC3` (e.g. UTF-8 prefix), you
> get the value `-61`. Passing that to `isalpha()` is **undefined
> behaviour** — the `<ctype.h>` functions are only defined for inputs in
> `[0, UCHAR_MAX]` (or `EOF`).

**The rule**: always cast `char` to `unsigned char` before passing to
`<ctype.h>` (or before doing arithmetic on it).

```c
unsigned char c = (unsigned char)s[i];
if (isalpha(c)) ...
```

In `caesar.c` we sidestep `<ctype.h>` entirely (we test `c >= 'a' && c <= 'z'`
directly), but in `challenge.c` we do the case-fold by hand to keep the
example self-contained.

## Why try **all 26** shifts in the breaker?

You'd think you only need 25 (since shift=0 is "no encryption"). But
shift=0 is also a valid hypothesis — maybe the input wasn't actually
encrypted! By scoring it too, the breaker correctly reports "key=0" for
plaintext English input, instead of mangling perfectly readable text.

## Chi-squared, intuitively

Imagine a 26-bucket histogram. English has a known shape (E tall, Z tiny).
For each candidate decryption, build the histogram of its letters and
measure "how lumpy is this compared to English?". Wrong shifts produce
weird shapes — they'll have a tall bucket somewhere E shouldn't be, and
no bucket where E should be. χ² blows up. The right shift produces the
English shape; χ² is small.

The "(observed - expected)² / expected" form is the standard Pearson chi-
squared statistic. Why divide by `expected`? So that a deviation of "5 in
a bucket that should hold 100" counts more than "5 in a bucket that should
hold 5000".

## On short inputs the breaker can lie

Try this:

```bash
echo "Yes" | ./caesar -e -k 3 | ./caesar_break
```

With only 3 letters, the histogram is too noisy and chi-squared often
picks the wrong shift. The fix in real cryptanalysis is **bigram /
trigram frequencies** (count "TH", "HE", "IN"...) or a dictionary check.
That's a fun extension exercise.

## Assembly: the `caesar_byte` core

```asm
caesar_byte:
    ; c in edi, k in esi
    mov     eax, esi
    cdq                       ; sign-extend esi into edx:eax
    mov     ecx, 26
    idiv    ecx               ; eax = k/26, edx = k%26
    ; clamp negative remainder...
    lea     eax, [rdx+26]
    ; check ranges, compute (c - base + m) % 26 + base
```

GCC turns the `% 26` into an actual `idiv` rather than a magic-constant
multiplication, because the dividend (`k`) isn't bounded at compile time.
Inside the hot stream loop, though, GCC unrolls and uses a faster
"divide by multiplication" pattern when it can prove the bound.

## The "unfortunate" stream loop

`fgetc/fputc` in a per-byte loop is the slow but correct way. For real
performance you'd use `fread`/`fwrite` on a buffer (and we revisit this
in the 11-bmp-reader-writer and 15-tiny-http-server lectures). The
calculator's job here is to be clear, not fast.
