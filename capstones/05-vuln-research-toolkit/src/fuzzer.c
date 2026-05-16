/*
 * fuzzer.c — minimal mutation-based fuzzer.
 *
 * Loop:
 *   1. Pick a seed from the corpus directory.
 *   2. Apply random mutations: bit flip, byte add/sub, insert, splice.
 *   3. Spawn the target, pipe the mutated bytes to its stdin.
 *   4. Wait with a timeout.
 *   5. If the target exited via signal != SIGTERM, save the input to
 *      crashes/.
 *
 * Usage:
 *   fuzzer [-c CORPUS] [-o CRASHES] [-t SECONDS] [-T MS] -- ./target [args]
 *     -c CORPUS    directory of seed inputs (default: corpora/seeds)
 *     -o CRASHES   where to save crashing inputs (default: crashes)
 *     -t SECONDS   total fuzz budget (default 10)
 *     -T MS        per-exec timeout in ms (default 1000)
 *
 * NOT a coverage-guided fuzzer — that requires compiling the target
 * with __AFL_LOOP / __sanitizer_cov instrumentation or running it
 * under QEMU with edge-tracking. This is the "dumb" version, which
 * still finds many bugs in real software (see Miller's classic 1990
 * fuzzing paper).
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_SEED_SIZE  (256 * 1024)
#define MAX_MUTATIONS  16

typedef struct { unsigned char *buf; size_t len; } blob_t;

static int seed_load(const char *dir, blob_t **out, int *n_out)
{
    DIR *d = opendir(dir);
    if (!d) { perror(dir); return -1; }
    struct dirent *e;
    blob_t *arr = NULL;
    int n = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char path[PATH_MAX];
        int pn = snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (pn < 0 || (size_t)pn >= sizeof path) continue;
        struct stat st;
        if (stat(path, &st) < 0 || !S_ISREG(st.st_mode)) continue;
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        unsigned char *b = malloc((size_t)st.st_size);
        if (!b) { fclose(f); continue; }
        if (fread(b, 1, (size_t)st.st_size, f) != (size_t)st.st_size) { free(b); fclose(f); continue; }
        fclose(f);
        arr = realloc(arr, ((size_t)n + 1) * sizeof *arr);
        if (!arr) { free(b); break; }
        arr[n].buf = b;
        arr[n].len = (size_t)st.st_size;
        n++;
    }
    closedir(d);
    *out = arr;
    *n_out = n;
    if (n == 0) { fprintf(stderr, "no seeds in %s\n", dir); return -1; }
    return 0;
}

/* simple mutations */
static void mut_flip_bit(blob_t *b)
{
    if (b->len == 0) return;
    size_t i = (size_t)rand() % b->len;
    int bit = rand() & 7;
    b->buf[i] ^= (unsigned char)(1 << bit);
}
static void mut_byte_op(blob_t *b)
{
    if (b->len == 0) return;
    size_t i = (size_t)rand() % b->len;
    int op = rand() & 3;
    if      (op == 0) b->buf[i] += (unsigned char)((rand() & 0x1F) - 0x10);
    else if (op == 1) b->buf[i]  = (unsigned char)(rand() & 0xFF);
    else if (op == 2) b->buf[i]  = 0;
    else              b->buf[i]  = 0xFF;
}
static void mut_insert(blob_t *b)
{
    if (b->len + 16 > MAX_SEED_SIZE) return;
    size_t insert_at = (size_t)rand() % (b->len + 1);
    int n = rand() & 0xF;
    unsigned char *nb = realloc(b->buf, b->len + (size_t)n);
    if (!nb) return;
    b->buf = nb;
    memmove(b->buf + insert_at + n, b->buf + insert_at, b->len - insert_at);
    for (int k = 0; k < n; k++) b->buf[insert_at + (size_t)k] = (unsigned char)(rand() & 0xFF);
    b->len += (size_t)n;
}
static void mut_truncate(blob_t *b)
{
    if (b->len <= 1) return;
    size_t cut = ((size_t)rand() % b->len) / 2;
    b->len -= cut;
}

static void mutate(blob_t *b)
{
    int k = 1 + (rand() % MAX_MUTATIONS);
    for (int i = 0; i < k; i++) {
        int op = rand() & 3;
        if      (op == 0) mut_flip_bit(b);
        else if (op == 1) mut_byte_op(b);
        else if (op == 2) mut_insert(b);
        else              mut_truncate(b);
    }
}

static blob_t blob_dup(const blob_t *s)
{
    blob_t b = { .buf = malloc(s->len > 0 ? s->len : 1), .len = s->len };
    if (b.buf && s->len) memcpy(b.buf, s->buf, s->len);
    return b;
}

static double mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

/* Run target with `b` on stdin, with timeout_ms. Returns status word from
 * waitpid; sets *killed_by_timeout=1 if we had to kill it. */
static int run_once(char **argv, const blob_t *b, long timeout_ms, int *killed_by_timeout)
{
    *killed_by_timeout = 0;
    int pipefd[2];
    if (pipe(pipefd) < 0) return -1;

    pid_t pid = fork();
    if (pid < 0) { close(pipefd[0]); close(pipefd[1]); return -1; }
    if (pid == 0) {
        close(pipefd[1]);
        dup2(pipefd[0], 0);
        close(pipefd[0]);
        /* discard the child's stdout/stderr — we only care about its exit */
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); close(devnull); }
        /* New process group so a hung child can be killed cleanly. */
        setpgid(0, 0);
        /* Disable core dumps. Without this, a SIGSEGV triggers
         * systemd-coredump / apport which holds the child in "dying"
         * state for hundreds of ms. PR_SET_DUMPABLE=0 skips the dump
         * handler entirely; setrlimit isn't enough on Ubuntu because
         * the kernel still pipes to apport before honoring the limit. */
        prctl(PR_SET_DUMPABLE, 0);
        struct rlimit rl = { .rlim_cur = 0, .rlim_max = 0 };
        setrlimit(RLIMIT_CORE, &rl);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pipefd[0]);
    /* feed input and close (signals EOF) */
    ssize_t off = 0;
    while ((size_t)off < b->len) {
        ssize_t w = write(pipefd[1], b->buf + off, b->len - (size_t)off);
        if (w < 0) { if (errno == EINTR) continue; if (errno == EPIPE) break; perror("write"); break; }
        off += w;
    }
    close(pipefd[1]);

    /* poll for completion with timeout */
    double deadline = mono() + (double)timeout_ms / 1000.0;
    int status = 0;
    for (;;) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) return status;
        if (r < 0)    return -1;
        if (mono() >= deadline) {
            kill(-pid, SIGKILL);     /* kill the whole pgroup */
            *killed_by_timeout = 1;
            waitpid(pid, &status, 0);
            return status;
        }
        usleep(1000);
    }
}

static int save_crash(const char *dir, int idx, const blob_t *b)
{
    char path[PATH_MAX];
    int n = snprintf(path, sizeof path, "%s/crash-%04d.bin", dir, idx);
    if (n < 0 || (size_t)n >= sizeof path) return -1;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror(path); return -1; }
    ssize_t off = 0;
    while ((size_t)off < b->len) {
        ssize_t w = write(fd, b->buf + off, b->len - (size_t)off);
        if (w < 0) { if (errno == EINTR) continue; close(fd); return -1; }
        off += w;
    }
    close(fd);
    return 0;
}

int main(int argc, char **argv)
{
    const char *corpus_dir = "corpora/seeds";
    const char *crashes_dir = "crashes";
    double budget = 10.0;
    /* Default per-exec timeout: 2000 ms. On Ubuntu / systemd-coredump
     * systems, a crashing child is held by the kernel for ~1 second
     * while apport processes the dump. Lower timeouts will misclassify
     * fast-crashing children as "hung". See notes.md. */
    long  timeout_ms = 2000;

    int i = 1;
    while (i < argc && argv[i][0] == '-') {
        if      (!strcmp(argv[i], "-c") && i + 1 < argc) corpus_dir = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) crashes_dir = argv[++i];
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) budget = atof(argv[++i]);
        else if (!strcmp(argv[i], "-T") && i + 1 < argc) timeout_ms = atol(argv[++i]);
        else if (!strcmp(argv[i], "--"))                 { i++; break; }
        else { fprintf(stderr, "unknown flag: %s\n", argv[i]); return 1; }
        i++;
    }
    if (i >= argc) { fputs("usage: fuzzer [opts] -- ./target [args]\n", stderr); return 1; }

    char **target_argv = argv + i;

    blob_t *seeds = NULL;
    int n_seeds = 0;
    if (seed_load(corpus_dir, &seeds, &n_seeds) < 0) return 1;

    mkdir(crashes_dir, 0755);
    srand((unsigned)time(NULL) ^ (unsigned)getpid());

    double t0 = mono();
    long n_execs = 0, n_crashes = 0, n_timeouts = 0;

    while (mono() - t0 < budget) {
        blob_t b = blob_dup(&seeds[rand() % n_seeds]);
        mutate(&b);
        int timed_out = 0;
        int status = run_once(target_argv, &b, timeout_ms, &timed_out);
        n_execs++;
        if (status < 0) { free(b.buf); continue; }
        if (timed_out) {
            n_timeouts++;
            free(b.buf);
            continue;
        }
        if (WIFSIGNALED(status)) {
            int sig = WTERMSIG(status);
            /* SIGPIPE is normal if the target reads less than we wrote */
            if (sig != SIGPIPE) {
                if (save_crash(crashes_dir, (int)n_crashes, &b) == 0) {
                    fprintf(stderr, "[+] crash #%ld  sig=%d (%s)  size=%zu\n",
                            n_crashes, sig, strsignal(sig), b.len);
                }
                n_crashes++;
            }
        }
        free(b.buf);
    }

    fprintf(stderr, "\nfuzzer: %ld execs, %ld crashes, %ld timeouts in %.1fs (%.0f execs/s)\n",
            n_execs, n_crashes, n_timeouts, mono() - t0,
            (double)n_execs / (mono() - t0));

    for (int j = 0; j < n_seeds; j++) free(seeds[j].buf);
    free(seeds);
    return n_crashes > 0 ? 0 : 2;
}
