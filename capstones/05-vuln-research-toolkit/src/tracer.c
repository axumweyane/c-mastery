/*
 * tracer.c — minimal ptrace-based syscall tracer (poor man's strace).
 *
 *   tracer -- ./target [args]
 *
 * Reports each syscall the target makes, with arguments and return
 * value, until the target exits. Useful when triaging a fuzzer crash:
 * "what files did the program open, what was its last syscall before
 * SIGSEGV".
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/reg.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

/* x86_64 System V: syscall number in orig_rax, args in rdi rsi rdx r10 r8 r9, return in rax. */

static const char *sysname(long n)
{
    switch (n) {
        case 0:  return "read";
        case 1:  return "write";
        case 2:  return "open";
        case 3:  return "close";
        case 5:  return "fstat";
        case 9:  return "mmap";
        case 10: return "mprotect";
        case 11: return "munmap";
        case 12: return "brk";
        case 13: return "rt_sigaction";
        case 14: return "rt_sigprocmask";
        case 21: return "access";
        case 39: return "getpid";
        case 60: return "exit";
        case 158:return "arch_prctl";
        case 218:return "set_tid_address";
        case 231:return "exit_group";
        case 257:return "openat";
        case 273:return "set_robust_list";
        case 302:return "prlimit64";
        case 318:return "getrandom";
        case 334:return "rseq";
        default: return "?";
    }
}

int main(int argc, char **argv)
{
    if (argc < 3 || strcmp(argv[1], "--") != 0) {
        fputs("usage: tracer -- ./target [args]\n", stderr);
        return 1;
    }
    char **target_argv = argv + 2;

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 2; }
    if (pid == 0) {
        if (ptrace(PTRACE_TRACEME, 0, 0, 0) < 0) { perror("PTRACE_TRACEME"); _exit(127); }
        raise(SIGSTOP);   /* stop until parent attaches PTRACE_SETOPTIONS */
        execvp(target_argv[0], target_argv);
        _exit(127);
    }

    int status;
    waitpid(pid, &status, 0);
    ptrace(PTRACE_SETOPTIONS, pid, 0, PTRACE_O_TRACESYSGOOD);
    int in_syscall = 0;
    long pending_nr = -1;
    unsigned long pending_args[6] = {0};

    for (;;) {
        if (ptrace(PTRACE_SYSCALL, pid, 0, 0) < 0) break;
        if (waitpid(pid, &status, 0) < 0) break;
        if (WIFEXITED(status))      { fprintf(stderr, "[exited rc=%d]\n", WEXITSTATUS(status)); break; }
        if (WIFSIGNALED(status))    { fprintf(stderr, "[signaled %s]\n", strsignal(WTERMSIG(status))); break; }
        if (!WIFSTOPPED(status))    break;
        int sig = WSTOPSIG(status);
        if (sig != (SIGTRAP | 0x80)) {
            /* Not a syscall stop. Could be a signal delivery — re-inject. */
            if (sig == SIGTRAP) continue;
            fprintf(stderr, "[signal %s] ", strsignal(sig));
            /* Forward the signal and let the tracee handle / die. */
            ptrace(PTRACE_CONT, pid, 0, sig);
            waitpid(pid, &status, 0);
            if (WIFEXITED(status))   fprintf(stderr, "[exited rc=%d]\n", WEXITSTATUS(status));
            if (WIFSIGNALED(status)) fprintf(stderr, "[signaled %s]\n", strsignal(WTERMSIG(status)));
            break;
        }

        struct user_regs_struct regs;
        if (ptrace(PTRACE_GETREGS, pid, 0, &regs) < 0) break;

        if (!in_syscall) {
            pending_nr = (long)regs.orig_rax;
            pending_args[0] = regs.rdi;
            pending_args[1] = regs.rsi;
            pending_args[2] = regs.rdx;
            pending_args[3] = regs.r10;
            pending_args[4] = regs.r8;
            pending_args[5] = regs.r9;
            in_syscall = 1;
        } else {
            long ret = (long)regs.rax;
            printf("%-12s(%#lx, %#lx, %#lx) = %ld\n",
                   sysname(pending_nr),
                   pending_args[0], pending_args[1], pending_args[2], ret);
            in_syscall = 0;
        }
    }
    return 0;
}
