/*
 * hello.c — the canonical first C program, with the WHY behind every line.
 *
 * Build:  gcc -std=c11 -Wall -Wextra -Wpedantic hello.c -o hello
 * Run:    ./hello
 *
 * Read this top-to-bottom; the comments are the lesson.
 */

/* <stdio.h> declares (does NOT define) the standard I/O API: printf, fputs,
 * fopen, FILE, stdin, stdout, stderr ... The actual implementation lives in
 * libc (glibc on Ubuntu) and is linked in automatically by `gcc`. */
#include <stdio.h>

/* Hosted-environment C entry point. The signature `int main(void)` is one of
 * two forms the standard guarantees works (the other is `int main(int argc,
 * char **argv)`). Writing `void main()` is non-standard — don't do it. */
int main(void)
{
    /* printf returns the number of characters written, or a negative value on
     * error. We could ignore it, but if stdout is a pipe to a closed reader
     * we'd silently lose output. Capture and check. */
    int n = printf("Hello, World!\n");
    if (n < 0) {
        /* fputs writes to stderr without going through printf's format
         * machinery — useful when something is wrong with stdout. */
        fputs("printf failed\n", stderr);
        return 1;
    }

    /* Returning 0 from main tells the OS "success". On Linux this becomes the
     * process's exit status; check it from a shell with `echo $?`. */
    return 0;
}
