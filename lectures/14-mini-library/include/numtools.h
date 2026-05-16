/*
 * numtools.h — public API for libnumtools.
 *
 * Library version is encoded both as compile-time macros (NT_VERSION_*)
 * and a runtime function (nt_version_string).
 */

#ifndef NUMTOOLS_H
#define NUMTOOLS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_VERSION_MAJOR 1
#define NT_VERSION_MINOR 0
#define NT_VERSION_PATCH 0

/* Greatest common divisor. Handles negative inputs (returns |gcd|). */
int           nt_gcd(int a, int b);

/* Least common multiple. Returns 0 if a == 0 || b == 0. */
long long     nt_lcm(int a, int b);

/* Deterministic Miller-Rabin primality test for unsigned 64-bit n. */
int           nt_isprime(uint64_t n);

/* Returns n! in *out. Returns 0 on success, -1 if it would overflow
 * unsigned long long. */
int           nt_factorial(int n, unsigned long long *out);

/* (base ^ exp) mod m, computed in O(log exp). */
uint64_t      nt_pow_mod(uint64_t base, uint64_t exp, uint64_t mod);

/* Returns a static const string of the form "numtools-1.0.0". */
const char   *nt_version_string(void);

#ifdef __cplusplus
}
#endif

#endif /* NUMTOOLS_H */
