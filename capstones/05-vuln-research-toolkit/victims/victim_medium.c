/*
 * victim_medium.c — intentionally vulnerable program.
 *
 * Reads input. If the input starts with byte 0xDE 0xAD, it dereferences
 * a NULL pointer. Otherwise it processes normally.
 *
 * This is a CTF-style "find the magic input" bug — the fuzzer should
 * discover the 0xDE 0xAD prefix purely through mutation if seeded with
 * benign input.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    unsigned char buf[64];
    ssize_t n = read(0, buf, sizeof buf);
    if (n < 2) return 0;
    if (buf[0] == 0xDE && buf[1] == 0xAD) {
        /* Pretend we use a pointer we didn't initialize. */
        volatile int *p = NULL;
        *p = 42;          /* SIGSEGV at address 0 */
    }
    write(1, "ok\n", 3);
    return 0;
}
