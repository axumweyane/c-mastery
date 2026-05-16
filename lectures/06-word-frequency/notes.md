# Lecture 06 — Notes

## Open-addressing in three rules

1. Capacity is a **power of two**, so `hash & (cap - 1)` is the bucket
   index (one AND vs one DIV — large speed win).
2. **Linear probing**: on a hash collision, try the next slot, then the
   next. Cache-friendly because adjacent slots are in the same cache line.
3. Resize at load factor **0.75**. Below that, probe chains stay short
   (expected ≤ 2.5 steps). Above that, performance falls off a cliff.

```c
size_t cap_pow2 = 64;
uint64_t mask   = cap_pow2 - 1;
uint64_t i      = fnv1a(key) & mask;
while (slots[i].key && strcmp(slots[i].key, key) != 0)
    i = (i + 1) & mask;
```

That's the entire hash-table find loop. The hardest part is **resizing**,
and even that is just "allocate 2x, rehash every live entry into the new
buffer, free the old buffer".

## Why FNV-1a?

- Tiny code (10 lines).
- Decent distribution on short strings.
- No third-party dependency.
- Lousy against adversarial inputs (use SipHash or murmur for those — see
  capstone 02).

## Memory cost

For the Hamlet test (~30k tokens, ~5k unique words):

| Component                | Bytes |
|--------------------------|------:|
| `slots[]` (cap=8192)     | ~131k |
| `strdup`'d keys (avg 5B) | ~25k  |
| Total                    | ~156k |

Tiny. The reservoir variant pinning capacity to 4N = 40 brings table
overhead down to ~256 bytes plus strdups — orders of magnitude smaller,
at the cost of approximate top-K.

## Reservoir / Space-Saving sketch

The challenge file implements a variant of Metwally et al.'s Space-Saving
algorithm. The crucial insight: in heavy-tailed (Zipfian) distributions,
the top-K are *much* more frequent than everything else, so even a noisy
candidate set will almost always include them.

Behaviour on a small input is unstable (try `--seed 1` vs `--seed 2`).
That's the price of bounded memory.

## The big lesson: bounded memory is a different problem

`wordfreq.c` and `challenge.c` answer slightly different questions:

- `wordfreq.c`: "Given the full text, what are the exact counts?"
- `challenge.c`: "Given a stream that might not fit in memory, give me a
  good guess at the top-K with bounded memory."

In real systems (logging pipelines, ad click-stream analysis, network
flow monitoring) you basically *only* get the second question — and
algorithms like Count-Min-Sketch, HyperLogLog, and Space-Saving are how
you answer it.

## Tiny asm note: FNV-1a unrolling

GCC at `-O2` doesn't vectorise FNV-1a (the dependency chain `h ^= b; h *= K`
is fundamentally sequential). It DOES unroll the loop ~4x and keep the
constant `0x100000001b3` in a register. Inner loop:

```asm
.L_fnv_loop:
    movzx   eax, BYTE PTR [rdi]
    xor     rsi, rax
    imul    rsi, rcx       ; rcx = 0x100000001b3
    add     rdi, 1
    cmp     BYTE PTR [rdi], 0
    jne     .L_fnv_loop
```

One byte per ~4 cycles on modern x86 — limited by the `imul` latency.
