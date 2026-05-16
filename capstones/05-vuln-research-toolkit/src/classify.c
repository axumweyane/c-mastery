/*
 * classify.c — replay a crashing input under ptrace and classify the bug.
 *
 *   classify <crash-file> -- ./target [args]
 *
 * Pipes the crash file to the target's stdin and watches via ptrace
 * until it dies. Captures the fatal signal and the faulting address
 * (from siginfo_t.si_addr). Classifies:
 *
 *   stack-overflow     — segfault near %rsp (within 16 KB)
 *   null-deref         — segfault at address < 4096
 *   heap-overflow      — segfault in or just past the [heap] mapping
 *   abort/assertion    — SIGABRT
 *   timeout            — never returned
 *   uncategorised      — any other signal
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    uintptr_t start, end;
    char     name[64];
} maprange_t;

static int load_maps(pid_t pid, maprange_t *out, int max)
{
    char path[64]; snprintf(path, sizeof path, "/proc/%d/maps", pid);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    int n = 0;
    while (fgets(line, sizeof line, f) && n < max) {
        uintptr_t a, b;
        char name[64] = {0};
        if (sscanf(line, "%lx-%lx %*s %*s %*s %*s %63s", &a, &b, name) >= 2) {
            out[n].start = a;
            out[n].end = b;
            snprintf(out[n].name, sizeof out[n].name, "%s", name);
            n++;
        }
    }
    fclose(f);
    return n;
}

static const char *classify_segfault(uintptr_t addr, uintptr_t rsp, pid_t pid)
{
    if (addr < 0x1000) return "null-deref";
    /* near %rsp: stack overflow */
    uintptr_t diff = addr > rsp ? addr - rsp : rsp - addr;
    if (diff < (16ULL << 10)) return "stack-overflow";
    /* check whether addr is in or near a mapped [heap] region */
    maprange_t maps[256];
    int n = load_maps(pid, maps, 256);
    for (int i = 0; i < n; i++) {
        if (strstr(maps[i].name, "[heap]")) {
            if (addr >= maps[i].start && addr < maps[i].end + 4096)
                return "heap-overflow";
        }
    }
    return "wild-pointer";
}

int main(int argc, char **argv)
{
    if (argc < 4 || strcmp(argv[2], "--") != 0) {
        fputs("usage: classify <crash-file> -- ./target [args]\n", stderr);
        return 1;
    }
    const char *crash_path = argv[1];
    char **target_argv = argv + 3;

    /* read crash input */
    int cfd = open(crash_path, O_RDONLY);
    if (cfd < 0) { perror(crash_path); return 2; }
    struct stat st; fstat(cfd, &st);
    unsigned char *crash_buf = malloc((size_t)st.st_size);
    if (!crash_buf) { close(cfd); return 2; }
    ssize_t got = 0;
    while (got < st.st_size) {
        ssize_t r = read(cfd, crash_buf + got, (size_t)(st.st_size - got));
        if (r < 0) { if (errno == EINTR) continue; close(cfd); free(crash_buf); return 2; }
        if (r == 0) break;
        got += r;
    }
    close(cfd);

    int pipefd[2];
    if (pipe(pipefd) < 0) { perror("pipe"); free(crash_buf); return 2; }

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); free(crash_buf); return 2; }
    if (pid == 0) {
        close(pipefd[1]);
        dup2(pipefd[0], 0);
        close(pipefd[0]);
        if (ptrace(PTRACE_TRACEME, 0, 0, 0) < 0) _exit(127);
        raise(SIGSTOP);
        execvp(target_argv[0], target_argv);
        _exit(127);
    }
    close(pipefd[0]);
    /* feed input */
    ssize_t off = 0;
    while (off < got) {
        ssize_t w = write(pipefd[1], crash_buf + off, (size_t)(got - off));
        if (w < 0) { if (errno == EINTR) continue; if (errno == EPIPE) break; break; }
        off += w;
    }
    close(pipefd[1]);
    free(crash_buf);

    int status;
    waitpid(pid, &status, 0);   /* initial SIGSTOP after PTRACE_TRACEME */
    ptrace(PTRACE_CONT, pid, 0, 0);

    /* Skip non-terminal stops (the post-execve SIGTRAP especially) until
     * we hit a real terminating signal or normal exit. */
    for (;;) {
        if (waitpid(pid, &status, 0) < 0) { perror("wait"); return 2; }
        if (WIFEXITED(status) || WIFSIGNALED(status)) break;
        if (WIFSTOPPED(status)) {
            int s = WSTOPSIG(status);
            if (s == SIGSEGV || s == SIGBUS || s == SIGABRT || s == SIGILL || s == SIGFPE) break;
            /* Forward anything else without injecting SIGTRAP (the execve stop). */
            ptrace(PTRACE_CONT, pid, 0, s == SIGTRAP ? 0 : s);
            continue;
        }
        break;
    }

    if (WIFEXITED(status)) {
        printf("signal=none  exit=%d  category=clean-exit\n", WEXITSTATUS(status));
        return 0;
    }
    if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        printf("signal=%s  fault_at=N/A  category=%s\n",
               strsignal(sig),
               sig == SIGABRT ? "abort/assertion" : "uncategorised");
        return 0;
    }
    if (!WIFSTOPPED(status)) { puts("category=unknown"); return 2; }
    int sig = WSTOPSIG(status);

    siginfo_t si;
    if (ptrace(PTRACE_GETSIGINFO, pid, 0, &si) < 0) {
        perror("PTRACE_GETSIGINFO");
        kill(pid, SIGKILL);
        return 2;
    }
    struct user_regs_struct regs;
    if (ptrace(PTRACE_GETREGS, pid, 0, &regs) < 0) {
        perror("PTRACE_GETREGS");
        kill(pid, SIGKILL);
        return 2;
    }

    uintptr_t fault_addr = (uintptr_t)si.si_addr;
    uintptr_t rip        = (uintptr_t)regs.rip;
    uintptr_t rsp        = (uintptr_t)regs.rsp;

    const char *cat = "uncategorised";
    if (sig == SIGSEGV || sig == SIGBUS) cat = classify_segfault(fault_addr, rsp, pid);
    else if (sig == SIGABRT)             cat = "abort/assertion";
    else if (sig == SIGILL)              cat = "illegal-instruction";
    else if (sig == SIGFPE)              cat = "fp-exception";

    printf("signal=%s  fault_at=0x%lx  rip=0x%lx  rsp=0x%lx  category=%s\n",
           strsignal(sig),
           (unsigned long)fault_addr, (unsigned long)rip, (unsigned long)rsp,
           cat);

    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
    return 0;
}
