#ifndef PLUGIN_IFACE_H
#define PLUGIN_IFACE_H

/* Version this header — every plugin must agree on this number.
 * Bumping it deprecates older plugins. */
#define PLUGIN_ABI_VERSION 1

typedef struct {
    int          abi_version;
    const char  *name;
    const char  *description;
    int        (*run)(int argc, char **argv);
} plugin_iface_t;

#endif /* PLUGIN_IFACE_H */
