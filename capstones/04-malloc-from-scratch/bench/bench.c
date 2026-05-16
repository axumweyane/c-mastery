/*
 * bench.c — micro-benchmark for kmalloc vs glibc malloc.
 *
 * When run normally, both calls are libc's malloc (sanity check).
 * When run with LD_PRELOAD=./libkmalloc.so, the "kmalloc" name in this
 * file still resolves to our static-libbed kmalloc, but the "malloc"
 * name now resolves to our shim too -- so the comparison is moot.
 *
 * The Makefile builds the bench against the static lib (so kmalloc is
 * our impl regardless of LD_PRELOAD), and just calls glibc by linking
 * dlsym(RTLD_NEXT, "malloc") under the "glibc" label.
 */

#define _GNU_SOURCE 1
#include <dlfcn.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern void *kmalloc(size_t);
extern void  kfree(void *);

static double mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

#define N 200000

int main(void)
{
    /* POSIX permits void*-to-function-pointer via dlsym, but ISO C does
     * not. Use a union to silence -Wpedantic without UB. */
    union { void *p; void *(*fn)(size_t); }   u_m;
    union { void *p; void  (*fn)(void *);  }  u_f;
    u_m.p = dlsym(RTLD_DEFAULT, "malloc");
    u_f.p = dlsym(RTLD_DEFAULT, "free");
    void *(*glibc_malloc)(size_t) = u_m.fn;
    void  (*glibc_free)(void *)   = u_f.fn;
    if (!glibc_malloc || !glibc_free) { fputs("dlsym failed\n", stderr); return 1; }

    /* Workload: alloc + free of varying sizes. */
    int sizes[] = { 16, 64, 256, 1024, 4096 };
    size_t nsizes = sizeof sizes / sizeof sizes[0];

    printf("\nbench: %d alloc/free pairs per size\n", N);
    printf("  %-10s  %10s  %10s\n", "size", "kmalloc s", "glibc s");

    for (size_t s = 0; s < nsizes; s++) {
        size_t sz = (size_t)sizes[s];
        double t0 = mono();
        for (int i = 0; i < N; i++) { void *p = kmalloc(sz); if (p) kfree(p); }
        double t1 = mono();
        double k = t1 - t0;

        t0 = mono();
        for (int i = 0; i < N; i++) { void *p = glibc_malloc(sz); if (p) glibc_free(p); }
        t1 = mono();
        double g = t1 - t0;

        printf("  %-10zu  %10.4f  %10.4f\n", sz, k, g);
    }
    return 0;
}
