/*
 * victim_easy.c — intentionally vulnerable program.
 *
 * A 16-byte stack buffer, read(2) is called with size 1024. Any input
 * longer than ~24 bytes corrupts saved %rbp + the return address, and
 * the process segfaults when `process()` returns. This is the classic
 * Stack Smashing for Fun and Profit demo (Aleph One, Phrack 49, 1996).
 *
 * Compile WITHOUT stack protection, FORTIFY, or PIE — see Makefile.
 */

#include <stdio.h>
#include <unistd.h>

static void process(void)
{
    char buf[16];
    /* read straight into the stack — write() count is the bug, not bounded */
    ssize_t n = read(0, buf, 1024);
    if (n < 0) n = 0;
    if (n < 16) buf[n] = '\0';
    write(1, "ok\n", 3);
}

int main(void)
{
    process();
    return 0;
}
