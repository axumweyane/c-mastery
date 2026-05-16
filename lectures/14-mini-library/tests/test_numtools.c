#include "numtools.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); fails++; } \
} while (0)

int main(void)
{
    /* gcd / lcm */
    CHECK(nt_gcd(12, 18) == 6);
    CHECK(nt_gcd(7, 13) == 1);
    CHECK(nt_gcd(-12, 18) == 6);
    CHECK(nt_gcd(0, 5) == 5);
    CHECK(nt_lcm(4, 6) == 12);
    CHECK(nt_lcm(0, 5) == 0);

    /* isprime */
    CHECK(!nt_isprime(0));
    CHECK(!nt_isprime(1));
    CHECK(nt_isprime(2));
    CHECK(nt_isprime(3));
    CHECK(!nt_isprime(4));
    CHECK(nt_isprime(17));
    CHECK(!nt_isprime(91));        /* 7 * 13 */
    CHECK(nt_isprime(7919));       /* 1000th prime */
    CHECK(!nt_isprime(1729));      /* Carmichael number — naive Fermat fails, Miller-Rabin should pass */
    CHECK(nt_isprime(2147483647)); /* 2^31 - 1 */
    CHECK(nt_isprime(2305843009213693951ULL)); /* 2^61 - 1 (Mersenne) */

    /* factorial */
    unsigned long long r;
    CHECK(nt_factorial(0, &r) == 0 && r == 1);
    CHECK(nt_factorial(5, &r) == 0 && r == 120);
    CHECK(nt_factorial(10, &r) == 0 && r == 3628800);
    CHECK(nt_factorial(20, &r) == 0 && r == 2432902008176640000ULL);
    CHECK(nt_factorial(21, &r) == -1);   /* overflow */
    CHECK(nt_factorial(-1, &r) == -1);

    /* pow_mod */
    CHECK(nt_pow_mod(2, 10, 1000) == 24);
    CHECK(nt_pow_mod(3, 5, 7) == 5);
    CHECK(nt_pow_mod(2, 1000000000000ULL, 1000003) == 16);

    /* version */
    CHECK(strcmp(nt_version_string(), "numtools-1.0.0") == 0);

    printf("test_numtools: %s (%d failures)\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}
