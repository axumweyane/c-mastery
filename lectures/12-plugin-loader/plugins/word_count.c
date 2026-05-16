#include <stdio.h>
#include <string.h>
#include "../plugin_iface.h"

static int run(int argc, char **argv)
{
    long bytes = 0;
    for (int i = 0; i < argc; i++) bytes += (long)strlen(argv[i]);
    printf("words=%d  bytes=%ld\n", argc, bytes);
    return 0;
}

plugin_iface_t plugin_iface = {
    .abi_version = PLUGIN_ABI_VERSION,
    .name        = "word_count",
    .description = "Report word/byte stats on argv",
    .run         = run,
};
