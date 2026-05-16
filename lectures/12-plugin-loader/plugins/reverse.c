#include <stdio.h>
#include <string.h>
#include "../plugin_iface.h"

static int run(int argc, char **argv)
{
    for (int i = 0; i < argc; i++) {
        size_t L = strlen(argv[i]);
        for (size_t k = L; k > 0; k--) putchar(argv[i][k - 1]);
        if (i + 1 < argc) putchar(' ');
    }
    putchar('\n');
    return 0;
}

plugin_iface_t plugin_iface = {
    .abi_version = PLUGIN_ABI_VERSION,
    .name        = "reverse",
    .description = "Reverse each argv string",
    .run         = run,
};
