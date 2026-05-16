/*
 * hello_nostdlib.c — "Hello, World" with **no libc, no startup files**.
 *
 * The point: see what printf hides.
 *  - printf calls write(2) (eventually).
 *  - write(2) is a Linux syscall: rax=1, rdi=fd, rsi=buf, rdx=count, syscall.
 *  - exit(2) is also a syscall: rax=60, rdi=status, syscall.
 *
 * Without libc there is no main(). The kernel jumps straight to _start
 * (the symbol named in the ELF header e_entry). We provide it ourselves.
 *
 * Build (must match the Makefile's nostdlib target — flags matter):
 *   gcc -std=c11 -O2 -nostdlib -nostartfiles -static -fno-stack-protector \
 *       -fno-asynchronous-unwind-tables -fno-pie -no-pie \
 *       hello_nostdlib.c -o hello_nostdlib
 *
 * Run:
 *   ./hello_nostdlib
 *   echo $?    # should print 0
 *
 * Linux x86_64 only. The inline asm uses the System V AMD64 syscall ABI.
 */

#if !defined(__x86_64__) || !defined(__linux__)
#error "hello_nostdlib only supports x86_64 Linux."
#endif

#include <stddef.h>   /* size_t — header-only, safe without libc */

/* sys_write: thin wrapper around the write(2) syscall.
 *
 * Returns the kernel's return value: bytes written, or a negative errno.
 * Marked static so it doesn't pollute the symbol table. */
static long sys_write(int fd, const void *buf, size_t count)
{
    long ret;
    /* AMD64 syscall ABI:
     *   rax  = syscall number (1 = write)
     *   rdi  = fd
     *   rsi  = buf
     *   rdx  = count
     *   syscall clobbers rcx and r11
     *
     * "=a"(ret) — output: rax → ret
     * "0"(...)  — input shares register with output 0 (rax)
     * "D","S","d" — rdi, rsi, rdx
     */
    __asm__ volatile (
        "syscall"
        : "=a"(ret)
        : "0"(1L), "D"((long)fd), "S"(buf), "d"(count)
        : "rcx", "r11", "memory"
    );
    return ret;
}

/* sys_exit: never returns. __attribute__((noreturn)) tells the compiler
 * "control does not flow past this", which lets it drop the implicit
 * return-to-caller and avoid warnings about missing returns. */
__attribute__((noreturn))
static void sys_exit(int status)
{
    __asm__ volatile (
        "syscall"
        :
        : "a"(60L), "D"((long)status)
        : "rcx", "r11", "memory"
    );
    __builtin_unreachable();
}

/* Manual strlen — libc isn't here to provide one. */
static size_t my_strlen(const char *s)
{
    const char *p = s;
    while (*p) p++;
    return (size_t)(p - s);
}

/* _start is the real ELF entry point. There is no setup (no argv parsing,
 * no environment, no atexit handlers, no stdio buffers). We must call exit
 * ourselves — returning would jump to garbage. */
void _start(void);
void _start(void)
{
    static const char msg[] = "Hello, World!\n";
    sys_write(1, msg, my_strlen(msg));
    sys_exit(0);
}
