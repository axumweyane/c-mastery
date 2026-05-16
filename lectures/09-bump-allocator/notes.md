# Lecture 09 — Notes

## Bench on this machine (1 M / 500 K nodes, 5 rounds)

| workload                     | malloc/free | custom        | speedup |
|------------------------------|-------------|---------------|---------|
| AST tree, 1M × 24 B nodes    | 0.136 s     | arena 0.035 s | **3.9×** |
| linked list, 500K × 16 B     | 0.042 s     | pool 0.009 s  | **4.5×** |

That's roughly typical. The bigger your allocations and the longer they
live, the closer malloc gets to a custom allocator — at the extreme it's
just one syscall (or zero, if jemalloc cached the chunk).

## Why arenas are so fast

The hot path is essentially:

```asm
arena_alloc:
    add     rsi, 7
    and     rsi, -8         ; align to 8
    mov     rax, [rdi+24]   ; load top
    add     rax, rsi
    cmp     rax, [rdi+8]    ; compare to cap
    ja      .Loom
    mov     [rdi+24], rax   ; store new top
    sub     rax, rsi
    add     rax, [rdi+0]    ; base
    ret
```

That's it. No size class lookup, no thread-cache, no syscall, no
metadata write, no atomic ops. Allocation is a load, an add, a compare,
and a store. Free is *nothing*.

By comparison, `malloc(24)` on glibc goes through tcache → fastbins →
smallbins, with lock contention if the thread cache is empty.

## When NOT to use an arena

- **Long-lived allocations with mixed lifetimes** — you can't free
  individual items, so memory grows unboundedly until reset.
- **Unknown total size** — you have to size the arena in advance (or
  build a chain-of-chunks "growing arena"; left as an exercise).
- **Returning allocated memory to a caller you don't control** —
  ownership semantics get confusing.

The right model: **one arena per logical unit of work**. Web request
handler? One arena, reset on response. Parsing a config file? One
arena, freed when config is loaded. Frame in a video game? One arena,
reset every frame.

## Why pool's free-list trick is clever

When a block is free, we don't *need* its contents. So we steal the
first `sizeof(void*)` bytes for our linked-list next-pointer. Zero
per-block bookkeeping — just `block_count * block_size` of raw bytes.

```
Initial:    [next=0x18][...][next=0x10][...][next=0x08][...][next=NULL]
                ^head -------> ^block1 -> ^block0
```

Allocate: pop head, return the block. The caller now owns those bytes,
including the now-stale "next" word.

Free: write our `free_head` pointer into the first 8 bytes, set
`free_head = block`.

LIFO — most recently freed is reused first. That's deliberate: the
freshly-freed block is **hot in cache**, so allocating it again is
nearly free.

## Alignment, the third argument

`arena_alloc(arena, n, align)` lets you specify alignment. Why does
this matter? Two reasons:

1. **Correctness.** Some types (`double`, SIMD vectors, atomics)
   require natural alignment. Misaligned access is UB on the
   strict-alignment-only architectures (some ARM, SPARC); on x86_64
   it merely hurts performance.
2. **Performance.** Cache-line alignment (64 B on x86) ensures a
   single load fetches the whole struct in one cycle.

Use `_Alignof(T)` (C11) to ask the compiler the right alignment for
type `T`. It's like `sizeof` for alignment.

## What ASan thinks of arenas

ASan's red-zone trick (poisoned bytes between allocations to detect
overruns) doesn't apply to arenas — they're one big mapped region from
ASan's perspective. The trade-off: faster, but less safety net.

You CAN mark arena memory as poisoned manually:
`ASAN_POISON_MEMORY_REGION(ptr, n)`. We don't, here, to keep the
lecture readable.
