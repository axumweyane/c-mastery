/*
 * numtools.c — implementation of libnumtools.
 */

#include "numtools.h"

#include <stddef.h>
#include <stdint.h>

int nt_gcd(int a, int b)
{
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    while (b != 0) {
        int t = b;
        b = a % b;
        a = t;
    }
    return a;
}

long long nt_lcm(int a, int b)
{
    if (a == 0 || b == 0) return 0;
    long long g = nt_gcd(a, b);
    long long la = a < 0 ? -(long long)a : (long long)a;
    long long lb = b < 0 ? -(long long)b : (long long)b;
    return (la / g) * lb;
}

/* Modular multiplication that avoids 128-bit overflow on x86_64. */
static uint64_t mulmod(uint64_t a, uint64_t b, uint64_t m)
{
    return (uint64_t)((__uint128_t)a * (__uint128_t)b % m);
}

uint64_t nt_pow_mod(uint64_t base, uint64_t exp, uint64_t mod)
{
    if (mod == 1) return 0;
    uint64_t result = 1;
    base %= mod;
    while (exp > 0) {
        if (exp & 1) result = mulmod(result, base, mod);
        base = mulmod(base, base, mod);
        exp >>= 1;
    }
    return result;
}

/* Deterministic Miller-Rabin: for n < 3,317,044,064,679,887,385,961,981
 * the witnesses {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37} are enough. */
static int miller_rabin(uint64_t n, uint64_t a)
{
    if (n % a == 0) return n == a;
    uint64_t d = n - 1;
    int r = 0;
    while ((d & 1) == 0) { d >>= 1; r++; }
    uint64_t x = nt_pow_mod(a, d, n);
    if (x == 1 || x == n - 1) return 1;
    for (int i = 0; i < r - 1; i++) {
        x = mulmod(x, x, n);
        if (x == n - 1) return 1;
    }
    return 0;
}

int nt_isprime(uint64_t n)
{
    if (n < 2) return 0;
    static const uint64_t W[] = { 2,3,5,7,11,13,17,19,23,29,31,37 };
    for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) {
        if (!miller_rabin(n, W[i])) return 0;
    }
    return 1;
}

int nt_factorial(int n, unsigned long long *out)
{
    if (!out) return -1;
    if (n < 0)  return -1;
    if (n > 20) return -1;  /* 21! > ULLONG_MAX */
    unsigned long long r = 1;
    for (int i = 2; i <= n; i++) r *= (unsigned long long)i;
    *out = r;
    return 0;
}

#define NT_STR(x) NT_STR_(x)
#define NT_STR_(x) #x
const char *nt_version_string(void)
{
    return "numtools-" NT_STR(NT_VERSION_MAJOR) "." NT_STR(NT_VERSION_MINOR) "." NT_STR(NT_VERSION_PATCH);
}
