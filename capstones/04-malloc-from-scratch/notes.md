# Capstone 04 — Notes

## Bench on this machine (200k alloc/free pairs per size)

| size | kmalloc | glibc |
|-----:|--------:|------:|
|   16 |  2.2 ms | 1.1 ms |
|   64 |  2.1 ms | 1.1 ms |
|  256 |  3.0 ms | 1.1 ms |
| 1024 |  3.2 ms | 1.1 ms |
| 4096 |  2.9 ms | 2.7 ms |

Our allocator is ~2x slower than glibc's ptmalloc on small allocations.
That's expected: glibc has a fastbin (per-thread cache) that skips locks
entirely for hot-path allocations. We use one global mutex.

At the mmap-threshold boundary (4096), we close the gap — both impls
fall back to `mmap` for that size and the per-call overhead dominates.

A real production allocator (jemalloc / mimalloc) would be 2-4x **faster**
than glibc on this workload by being clever about cache lines and
thread-local arenas.

## The LD_PRELOAD challenge: who allocates before YOU do?

A naive interposer:

```c
void *malloc(size_t s) { return my_malloc(s); }
```

...immediately segfaults under `LD_PRELOAD` on a typical Linux system.
Why? Because:

1. The dynamic loader starts loading dependencies of the target binary.
2. `libc.so` and `libpthread.so` initialize.
3. During pthread setup, glibc calls `dlsym(RTLD_NEXT, ...)` to look up
   `malloc` — and the resolver itself **calls malloc**.
4. Our `malloc` runs, but its arena isn't initialised yet.

The fix: a **bootstrap heap** — a small static buffer that we hand out
slices from before our `__attribute__((constructor))` runs. After
init, real `kmalloc` takes over:

```c
static char boot_buf[64*1024];
static size_t boot_off = 0;
static int kmalloc_ready = 0;

__attribute__((constructor))
static void kmalloc_init(void) { kmalloc_ready = 1; }

void *malloc(size_t s) {
    return kmalloc_ready ? kmalloc(s) : boot_alloc(s);
}
void free(void *p) {
    if (is_boot(p)) return;     /* boot allocations leak intentionally */
    kfree(p);
}
```

The boot allocations are never freed — they're 64 KB total and live for
the program's lifetime. Tiny price for sane bootstrapping.

## Why ASan and a custom malloc don't mix

If we built our `.so` with `-fsanitize=address`, ASan would interpose
malloc/free *before* we do — meaning our interposers never run. Or our
shim runs first and ASan can't track the allocations.

The Makefile builds the **debug variant without** the libc shim. It's
the kmalloc/kfree/krealloc API only, and ASan instruments those. The
shared library (the LD_PRELOAD-able one) is built `-O2` only.

If you need ASan + custom allocator, you have to use ASan's
[custom-allocator interceptor API](https://github.com/llvm/llvm-project/blob/main/compiler-rt/include/sanitizer/allocator_interface.h),
not LD_PRELOAD.

## Layout of a block

```
[header:24][payload:size][footer:24]
^                        ^
hdr_t                    hdr_t (copy of header for back-walk)
```

24 bytes overhead per allocation is not great. Production allocators
keep size in a single word (8 bytes) and infer the rest from bin
arithmetic. We trade compactness for a clearer demo.

## Coalescing — punted

When we free a block, the textbook move is to check the **previous**
and **next** physically-adjacent blocks (via the footer chain) and
merge if they're free. This prevents fragmentation.

Our `kfree` does **not** coalesce. The free-list still services
subsequent mallocs correctly, but a long-running program will see its
arena fragment. For typical batch workloads (alloc N things, free
them all) this isn't visible. For a long-lived server, you'd care.

Adding it: ~30 lines, walk `foot_of(h)+1` and `h-1`'s footer to find
neighbors. Skipped to keep this capstone digestible.

## Real-world testing

```bash
LD_PRELOAD=$PWD/build/libkmalloc.so /bin/ls
LD_PRELOAD=$PWD/build/libkmalloc.so /bin/cat README.md
LD_PRELOAD=$PWD/build/libkmalloc.so python3 -c "print(sum(range(1000)))"
```

Python is a particularly stress-y test: the interpreter does thousands
of small allocations during startup. Watching `strace -e mmap`
alongside `LD_PRELOAD=...` you can see our `mmap` calls grow the arena
in 1 MB chunks instead of glibc's `brk`-then-`mmap` pattern.
