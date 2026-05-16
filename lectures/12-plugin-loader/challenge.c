/*
 * challenge.c — host_chain: feed argv through every plugin in sequence.
 *
 * Each plugin's stdout is captured, split on whitespace, and used as
 * the next plugin's argv. Final output is printed to the host's stdout.
 *
 * Pipeline order = alphabetical filename order, which gives:
 *   reverse  -> upper  -> word_count
 *
 * (reverse 'Hello' = 'olleH', then upper 'OLLEH', then word_count.)
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "plugin_iface.h"

#define MAX_PLUGINS 64
#define MAX_TOK     1024

typedef struct {
    char            path[PATH_MAX];
    void           *handle;
    plugin_iface_t *iface;
} loaded_t;

static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int has_so(const char *n) { size_t L = strlen(n); return L > 3 && !strcmp(n + L - 3, ".so"); }

static const char *pick_dir(char *buf, size_t buflen, const char *argv0)
{
    const char *env = getenv("PLUGIN_DIR");
    if (env && *env) { struct stat st; if (!stat(env,&st) && S_ISDIR(st.st_mode)) return env; }
    struct stat st;
    if (!stat("./plugins", &st) && S_ISDIR(st.st_mode)) return "./plugins";
    char self[PATH_MAX]; snprintf(self, sizeof self, "%s", argv0);
    snprintf(buf, buflen, "%s/plugins", dirname(self));
    if (!stat(buf, &st) && S_ISDIR(st.st_mode)) return buf;
    return NULL;
}

/* Run one plugin with the given argv, capturing its stdout into *out_buf.
 * Caller frees *out_buf. Returns plugin's exit code, or negative on host error. */
static int run_capturing(plugin_iface_t *iface, int argc, char **argv,
                          char **out_buf, size_t *out_len)
{
    int fds[2];
    if (pipe(fds) < 0) return -1;

    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return -1; }
    if (pid == 0) {
        close(fds[0]);
        if (dup2(fds[1], 1) < 0) _exit(127);
        close(fds[1]);
        /* the plugin lives in the same process as the parent dlopen — but
         * after fork() the child has its own copy of memory + handles, so
         * calling iface->run is safe. */
        int r = iface->run(argc, argv);
        fflush(stdout);
        _exit(r == 0 ? 0 : 1);
    }
    close(fds[1]);

    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    if (!buf) { close(fds[0]); waitpid(pid, NULL, 0); return -1; }
    for (;;) {
        if (len + 1024 > cap) { size_t nc = cap * 2; char *nb = realloc(buf, nc); if (!nb) { free(buf); close(fds[0]); waitpid(pid, NULL, 0); return -1; } buf = nb; cap = nc; }
        ssize_t r = read(fds[0], buf + len, cap - len);
        if (r < 0) {
            if (errno == EINTR) continue;
            free(buf); close(fds[0]); waitpid(pid, NULL, 0); return -1;
        }
        if (r == 0) break;
        len += (size_t)r;
    }
    close(fds[0]);

    int st;
    waitpid(pid, &st, 0);
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;

    *out_buf = buf;
    *out_len = len;
    return rc;
}

/* Split a buffer into whitespace-separated tokens, max MAX_TOK. Returns count.
 * Tokens point into the buffer (NUL-terminated by in-place edit). */
static int split_ws(char *buf, size_t len, char *toks[], int max)
{
    int n = 0;
    size_t i = 0;
    while (i < len && n < max) {
        while (i < len && isspace((unsigned char)buf[i])) i++;
        if (i >= len) break;
        toks[n++] = buf + i;
        while (i < len && !isspace((unsigned char)buf[i])) i++;
        if (i < len) buf[i++] = '\0';
    }
    return n;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fputs("usage: host_chain <text...> \n", stderr);
        return 1;
    }
    char dirbuf[PATH_MAX];
    const char *dir = pick_dir(dirbuf, sizeof dirbuf, argv[0]);
    if (!dir) { fputs("plugins/ directory not found\n", stderr); return 1; }

    /* List + sort */
    char *names[MAX_PLUGINS];
    int nn = 0;
    DIR *d = opendir(dir);
    if (!d) { perror(dir); return 1; }
    struct dirent *e;
    while ((e = readdir(d)) && nn < MAX_PLUGINS) {
        if (!has_so(e->d_name)) continue;
        names[nn] = strdup(e->d_name);
        if (!names[nn]) break;
        nn++;
    }
    closedir(d);
    qsort(names, (size_t)nn, sizeof names[0], cmp_str);

    /* Load all */
    loaded_t list[MAX_PLUGINS];
    int n = 0;
    for (int i = 0; i < nn; i++) {
        char path[PATH_MAX];
        int pn = snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        if (pn < 0 || (size_t)pn >= sizeof path) { free(names[i]); continue; }
        void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!h) { fprintf(stderr, "%s: %s\n", path, dlerror()); free(names[i]); continue; }
        plugin_iface_t *iface = dlsym(h, "plugin_iface");
        if (!iface || iface->abi_version != PLUGIN_ABI_VERSION) {
            fprintf(stderr, "%s: bad ABI\n", path);
            dlclose(h); free(names[i]); continue;
        }
        snprintf(list[n].path, sizeof list[n].path, "%s", path);
        list[n].handle = h; list[n].iface = iface;
        n++;
        free(names[i]);
    }
    if (n == 0) { fputs("no plugins\n", stderr); return 1; }

    /* Initial argv = command-line args. */
    int   cur_argc = argc - 1;
    char *cur_argv_storage = NULL;     /* current backing buffer (may be NULL initially) */
    char **cur_argv = argv + 1;
    char *cur_argv_alloc[MAX_TOK] = {0};
    (void)cur_argv_alloc;

    for (int i = 0; i < n; i++) {
        char *out = NULL;
        size_t outlen = 0;
        int rc = run_capturing(list[i].iface, cur_argc, cur_argv, &out, &outlen);
        if (rc < 0 || !out) { fprintf(stderr, "stage %d (%s) failed\n", i, list[i].iface->name); free(cur_argv_storage); return 2; }

        free(cur_argv_storage);
        cur_argv_storage = out;

        /* Split the output into tokens for the next stage */
        static char *toks[MAX_TOK];
        cur_argc = split_ws(out, outlen, toks, MAX_TOK);
        cur_argv = toks;

        if (i == n - 1) {
            /* final stage: emit captured output as-is (preserve original whitespace) */
            fwrite(out, 1, outlen, stdout);
        }
    }

    free(cur_argv_storage);
    for (int i = 0; i < n; i++) dlclose(list[i].handle);
    return 0;
}
