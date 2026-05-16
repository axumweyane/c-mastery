#include <ctype.h>
#include <stdio.h>
#include "../plugin_iface.h"

static int run(int argc, char **argv)
{
    for (int i = 0; i < argc; i++) {
        for (char *p = argv[i]; *p; p++) putchar(toupper((unsigned char)*p));
        if (i + 1 < argc) putchar(' ');
    }
    putchar('\n');
    return 0;
}

plugin_iface_t plugin_iface = {
    .abi_version = PLUGIN_ABI_VERSION,
    .name        = "upper",
    .description = "Uppercase each argv string",
    .run         = run,
};
