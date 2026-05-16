/*
 * pmaze.c — pointer-maze walkthrough.
 *
 * This isn't a "useful program" — it's a guided tour. Compile, run, and
 * read the output alongside the code.
 */

#include <stdio.h>
#include <string.h>

/* ---- swap, three ways ---- */

/* 1) BROKEN: pass-by-value. swaps the function's local copies, not the
 *    caller's variables. */
static void swap_by_value(int a, int b)
{
    int t = a;
    a = b;
    b = t;
    /* a, b go out of scope here; the caller never sees the change. */
}

/* 2) WORKS: pass-by-pointer. Caller gives us addresses; we modify in place. */
static void swap_by_ptr(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}

/* 3) GENERIC: works on any type. Ugly but instructive. */
#define SWAP(a, b) do {                                  \
    char _tmp[sizeof (a) == sizeof (b) ? (long)sizeof (a) : -1]; \
    memcpy(_tmp,  &(a), sizeof (a));                     \
    memcpy(&(a),  &(b), sizeof (a));                     \
    memcpy(&(b), _tmp,  sizeof (a));                     \
} while (0)
/* The `: -1` causes a *compile-time* error if the two sizes don't match.
 * That's the trick: zero-length VLA is allowed; negative length is a
 * compile-time error. */

static void section(const char *title)
{
    printf("\n=== %s ===\n", title);
}

int main(void)
{
    section("1) swap by value");
    {
        int a = 1, b = 2;
        swap_by_value(a, b);
        printf("a=%d b=%d  (expected a=1 b=2 — unchanged!)\n", a, b);
    }

    section("2) swap by pointer");
    {
        int a = 1, b = 2;
        swap_by_ptr(&a, &b);
        printf("a=%d b=%d  (expected a=2 b=1)\n", a, b);
    }

    section("3) generic SWAP macro");
    {
        int a = 1, b = 2;
        SWAP(a, b);
        printf("ints  a=%d b=%d (expected 2,1)\n", a, b);

        double x = 1.5, y = 2.5;
        SWAP(x, y);
        printf("dbls  x=%g y=%g (expected 2.5, 1.5)\n", x, y);

        const char *s = "alpha", *t = "beta";
        SWAP(s, t);
        printf("strs  s=%s t=%s (expected beta, alpha)\n", s, t);
    }

    section("4) pointer crossword");
    {
        int x = 5;
        int *p = &x;
        int **pp = &p;
        printf(" x = %d\n", x);
        printf("*p = %d (== x)\n", *p);
        printf("**pp = %d (== x)\n", **pp);

        *pp = NULL;            /* the pointer p is now NULL — does NOT change x */
        printf("After *pp = NULL: p is now %p; x is still %d\n", (void*)p, x);
        /* *p here would be UB / segfault. We don't do it; the lesson is that
         * *pp wrote to the pointer, not through it. */
    }

    section("5) pointer arithmetic in disguise");
    {
        int arr[5] = { 10, 20, 30, 40, 50 };
        int *p = arr + 2;       /* p points at arr[2] */
        printf("p[0]=%d  p[-1]=%d  *(p+2)=%d\n", p[0], p[-1], *(p + 2));
        /* p[-1] is well-defined here: arr+2-1 == arr+1, in-range. UB only if
         * the resulting pointer is outside [arr, arr+5]. */
    }

    section("6) array decay surprise");
    {
        char buf[16] = "hello";
        printf("sizeof buf inside main      = %zu\n", sizeof buf);   /* 16 */
        /* Now in a function it would be 8 — buf decayed to char*. */
    }

    return 0;
}
