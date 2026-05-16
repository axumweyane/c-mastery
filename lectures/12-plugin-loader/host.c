/*
 * host.c — discover .so plugins in plugins/, run the requested one.
 *
 *   host --list                       enumerate available plugins
 *   host run <name> [args]            run named plugin with args
 *
 * Plugin search order:
 *   1. $PLUGIN_DIR (if set)
 *   2. ./plugins
 *   3. <directory of host binary>/plugins
 *
 * Build with: -ldl -rdynamic
 *   -ldl       to link libdl (dlopen, dlsym, ...)
 *   -rdynamic  so plugins can call back into host symbols if they wish
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "plugin_iface.h"

#define MAX_PLUGINS 64

typedef struct {
    char            path[PATH_MAX];
    void           *handle;
    plugin_iface_t *iface;
} loaded_t;

static int has_so_suffix(const char *name)
{
    size_t L = strlen(name);
    return L > 3 && strcmp(name + L - 3, ".so") == 0;
}

static const char *pick_dir(char *buf, size_t buflen, const char *argv0)
{
    const char *env = getenv("PLUGIN_DIR");
    if (env && *env) {
        struct stat st;
        if (stat(env, &st) == 0 && S_ISDIR(st.st_mode)) return env;
    }
    /* ./plugins relative to cwd */
    struct stat st;
    if (stat("./plugins", &st) == 0 && S_ISDIR(st.st_mode)) return "./plugins";

    /* dir-of-binary/plugins */
    char self[PATH_MAX];
    snprintf(self, sizeof self, "%s", argv0);
    char *dir = dirname(self);
    snprintf(buf, buflen, "%s/plugins", dir);
    if (stat(buf, &st) == 0 && S_ISDIR(st.st_mode)) return buf;

    return NULL;
}

/* Returns count loaded. On any individual plugin error, prints a message
 * to stderr and continues with the others. */
static int discover(const char *dir, loaded_t out[], int max)
{
    DIR *d = opendir(dir);
    if (!d) { perror(dir); return 0; }

    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < max) {
        if (!has_so_suffix(e->d_name)) continue;

        char path[PATH_MAX];
        int pn = snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (pn < 0 || (size_t)pn >= sizeof path) {
            fprintf(stderr, "skipping %s: path too long\n", e->d_name);
            continue;
        }

        /* RTLD_NOW = resolve all symbols at load time (catches mistakes
         * eagerly). RTLD_LOCAL = symbols don't pollute the global namespace,
         * keeping plugins isolated from each other. */
        void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!h) {
            fprintf(stderr, "skipping %s: dlopen failed: %s\n", path, dlerror());
            continue;
        }

        dlerror(); /* clear any stale error */
        plugin_iface_t *iface = (plugin_iface_t *)dlsym(h, "plugin_iface");
        const char *err = dlerror();
        if (err || !iface) {
            fprintf(stderr, "skipping %s: missing 'plugin_iface'\n", path);
            dlclose(h);
            continue;
        }
        if (iface->abi_version != PLUGIN_ABI_VERSION) {
            fprintf(stderr, "skipping %s: ABI %d != host ABI %d\n",
                    path, iface->abi_version, PLUGIN_ABI_VERSION);
            dlclose(h);
            continue;
        }
        if (!iface->name || !iface->run) {
            fprintf(stderr, "skipping %s: missing name or run()\n", path);
            dlclose(h);
            continue;
        }

        snprintf(out[n].path, sizeof out[n].path, "%s", path);
        out[n].handle = h;
        out[n].iface  = iface;
        n++;
    }
    closedir(d);
    return n;
}

static void unload(loaded_t list[], int n)
{
    for (int i = 0; i < n; i++) {
        if (list[i].handle) dlclose(list[i].handle);
    }
}

static int cmd_list(loaded_t list[], int n)
{
    for (int i = 0; i < n; i++) {
        printf("  %-12s  %s\n",
               list[i].iface->name,
               list[i].iface->description ? list[i].iface->description : "");
    }
    return 0;
}

static int cmd_run(loaded_t list[], int n, const char *name, int argc, char **argv)
{
    for (int i = 0; i < n; i++) {
        if (strcmp(list[i].iface->name, name) == 0) {
            return list[i].iface->run(argc, argv);
        }
    }
    fprintf(stderr, "plugin not found: '%s'\n", name);
    return 2;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fputs("usage: host --list\n       host run <name> [args]\n", stderr);
        return 1;
    }

    char dirbuf[PATH_MAX];
    const char *dir = pick_dir(dirbuf, sizeof dirbuf, argv[0]);
    if (!dir) { fputs("plugins/ directory not found\n", stderr); return 1; }

    loaded_t list[MAX_PLUGINS];
    int n = discover(dir, list, MAX_PLUGINS);
    int rc = 0;

    if (strcmp(argv[1], "--list") == 0) {
        rc = cmd_list(list, n);
    } else if (strcmp(argv[1], "run") == 0) {
        if (argc < 3) { fputs("usage: host run <name> [args]\n", stderr); rc = 1; }
        else rc = cmd_run(list, n, argv[2], argc - 3, argv + 3);
    } else {
        fputs("usage: host --list | host run <name> [args]\n", stderr);
        rc = 1;
    }

    unload(list, n);
    return rc;
}
