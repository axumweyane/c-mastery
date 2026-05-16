/*
 * example.c — demonstrates linking against libnumtools.
 *
 * Compile against static lib:  gcc example.c -L<dir> -lnumtools -o ex
 * Compile against shared lib:  same flags; loader picks the .so by SONAME.
 */

#include "numtools.h"
#include <stdio.h>

int main(void)
{
    printf("Using %s\n", nt_version_string());
    printf("gcd(48, 36) = %d\n", nt_gcd(48, 36));
    printf("lcm(4, 6)   = %lld\n", nt_lcm(4, 6));
    printf("17 is prime: %s\n", nt_isprime(17) ? "yes" : "no");
    printf("91 is prime: %s\n", nt_isprime(91) ? "yes" : "no");

    unsigned long long f;
    if (nt_factorial(10, &f) == 0) printf("10! = %llu\n", f);

    printf("3^7 mod 13 = %llu\n", (unsigned long long)nt_pow_mod(3, 7, 13));
    return 0;
}
