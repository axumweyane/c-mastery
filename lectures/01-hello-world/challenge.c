/*
 * challenge.c — harder variant of hello-world.
 *
 * Reads an optional name from argv[1] and prints a personalised greeting.
 * Validates that:
 *   - argc is sane
 *   - the name length fits a fixed buffer
 *   - the name contains only printable characters (no control chars / NUL bombs)
 *
 * Usage:
 *   ./challenge                # "Hello, World!"
 *   ./challenge Alice          # "Hello, Alice!"
 *   ./challenge "Dr. Strange"  # "Hello, Dr. Strange!"
 *
 * Exit codes:
 *   0  success
 *   1  usage error (too many args)
 *   2  invalid input (bad chars or too long)
 *   3  I/O error
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define MAX_NAME_LEN 64

static int validate_name(const char *name)
{
    size_t len = strlen(name);
    if (len == 0 || len > MAX_NAME_LEN) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        /* isprint is locale-dependent; we want a deterministic ASCII rule. */
        if (c < 0x20 || c > 0x7E) return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    const char *name = "World";

    if (argc > 2) {
        fputs("usage: challenge [name]\n", stderr);
        return 1;
    }
    if (argc == 2) {
        if (!validate_name(argv[1])) {
            fputs("invalid name: must be 1..64 printable ASCII chars\n", stderr);
            return 2;
        }
        name = argv[1];
    }

    if (printf("Hello, %s!\n", name) < 0) {
        fputs("write failed\n", stderr);
        return 3;
    }
    return 0;
}
