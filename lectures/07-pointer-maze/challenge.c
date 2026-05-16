/*
 * challenge.c — memcpy three ways, with a microbenchmark.
 *
 *   ./mcpy --test            run correctness tests
 *   ./mcpy --bench [N MB]    run timing benchmark
 *
 * Lessons:
 *  1) memcpy with strict-aliasing-safe `unsigned char *` is the baseline
 *  2) Widening to 64-bit words only helps when both pointers are aligned
 *  3) libc's memcpy beats both because it uses CPU-specific tricks
 *     (rep movsb on Ice Lake+, AVX-512 on bigger inputs, etc.)
 *
 * NOTE on `restrict`: real memcpy is declared with `__restrict__` on src
 * and dst — promising they don't overlap. If they do, behaviour is
 * undefined. memmove is the overlap-safe alternative.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- byte-by-byte ---- */
static void *memcpy_byte(void *restrict dst, const void *restrict src, size_t n)
{
    unsigned char       *d = dst;
    const unsigned char *s = src;
    while (n--) *d++ = *s++;
    return dst;
}

/* ---- word-at-a-time when alignment permits ---- */
static void *memcpy_word(void *restrict dst, const void *restrict src, size_t n)
{
    unsigned char       *d = dst;
    const unsigned char *s = src;

    /* Step 1: align dst on 8 bytes. */
    while (n > 0 && ((uintptr_t)d & 7u)) { *d++ = *s++; n--; }

    /* Step 2: if src is also aligned, copy 8 bytes at a time. */
    if (((uintptr_t)s & 7u) == 0) {
        uint64_t *dq = (uint64_t *)(void *)d;
        const uint64_t *sq = (const uint64_t *)(const void *)s;
        while (n >= 8) {
            *dq++ = *sq++;
            n -= 8;
        }
        d = (unsigned char *)dq;
        s = (const unsigned char *)sq;
    }

    /* Step 3: finish the tail. */
    while (n--) *d++ = *s++;
    return dst;
}

/* ---- delegate to libc ---- */
static void *memcpy_libc(void *restrict dst, const void *restrict src, size_t n)
{
    return memcpy(dst, src, n);
}

/* ---- benchmarking ---- */

static double mono_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

typedef void *(*copy_fn)(void *restrict, const void *restrict, size_t);

static double bench_once(copy_fn fn, void *dst, const void *src, size_t bytes, int reps)
{
    double t0 = mono_seconds();
    for (int i = 0; i < reps; i++) fn(dst, src, bytes);
    double t1 = mono_seconds();
    return t1 - t0;
}

static int run_bench(size_t mb)
{
    size_t bytes = mb * 1024UL * 1024UL;

    /* Use posix_memalign so both buffers are 64-byte aligned (cache line). */
    void *a = NULL;
    void *b = NULL;
    if (posix_memalign(&a, 64, bytes) != 0 || posix_memalign(&b, 64, bytes) != 0) {
        free(a); free(b);
        fputs("posix_memalign failed\n", stderr);
        return 2;
    }
    /* fill src with a pattern so the kernel actually maps the pages and the
     * benchmark measures memory bandwidth, not page-fault cost. */
    memset(a, 0xAB, bytes);
    memset(b, 0x00, bytes);

    int reps = (mb <= 16) ? 50 : (mb <= 64) ? 10 : 3;

    struct {
        const char *name;
        copy_fn fn;
    } variants[] = {
        { "byte",  memcpy_byte },
        { "word",  memcpy_word },
        { "libc",  memcpy_libc },
    };
    size_t nvar = sizeof variants / sizeof variants[0];

    printf("\nbenchmark: %zu MB, %d reps each\n", mb, reps);
    printf("  %-8s  %10s   %12s\n", "variant", "seconds", "GB/s");
    for (size_t i = 0; i < nvar; i++) {
        double s = bench_once(variants[i].fn, b, a, bytes, reps);
        double gbs = ((double)bytes * (double)reps) / s / 1e9;
        printf("  %-8s  %10.4f   %12.3f\n", variants[i].name, s, gbs);
    }

    free(a); free(b);
    return 0;
}

/* ---- correctness ---- */

static int run_correctness(void)
{
    /* small fixed sizes */
    const size_t sizes[] = { 0, 1, 7, 8, 9, 15, 16, 17, 4096, 4097, 1000003 };
    int rc = 0;
    for (size_t k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
        size_t n = sizes[k];
        unsigned char *src = malloc(n + 16);
        unsigned char *dst = malloc(n + 16);
        unsigned char *ref = malloc(n + 16);
        if (!src || !dst || !ref) { free(src); free(dst); free(ref); return 2; }
        for (size_t i = 0; i < n; i++) src[i] = (unsigned char)((i * 0x9E3779B1u) ^ 0xAA);
        /* offset by 0..7 to test misalignment */
        for (int off = 0; off < 8 && n + (size_t)off + 8 <= n + 16; off++) {
            memset(dst, 0xCC, n + 16);
            memset(ref, 0xCC, n + 16);
            memcpy_byte(dst + off, src, n);
            memcpy(ref + off, src, n);
            if (memcmp(dst + off, ref + off, n) != 0) {
                fprintf(stderr, "byte off=%d n=%zu mismatch\n", off, n);
                rc = 1;
            }
            memset(dst, 0xCC, n + 16);
            memcpy_word(dst + off, src, n);
            if (memcmp(dst + off, ref + off, n) != 0) {
                fprintf(stderr, "word off=%d n=%zu mismatch\n", off, n);
                rc = 1;
            }
        }
        free(src); free(dst); free(ref);
    }
    if (rc == 0) puts("memcpy correctness: PASS");
    return rc;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        fputs("usage: mcpy --test | --bench [MB]\n", stderr);
        return 1;
    }
    if (strcmp(argv[1], "--test") == 0) {
        return run_correctness();
    }
    if (strcmp(argv[1], "--bench") == 0) {
        size_t mb = (argc >= 3) ? (size_t)atoi(argv[2]) : 16;
        if (mb == 0 || mb > 2048) { fputs("MB out of range\n", stderr); return 1; }
        return run_bench(mb);
    }
    fputs("usage: mcpy --test | --bench [MB]\n", stderr);
    return 1;
}
