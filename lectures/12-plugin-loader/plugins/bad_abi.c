/* Intentionally wrong ABI version, used by test.sh to verify host
 * rejects mismatched plugins. */
#include <stdio.h>
#include "../plugin_iface.h"

static int run(int argc, char **argv)
{
    (void)argc; (void)argv;
    fputs("bad_abi.run called -- this should NEVER happen\n", stderr);
    return 99;
}

plugin_iface_t plugin_iface = {
    .abi_version = PLUGIN_ABI_VERSION + 999,   /* wrong on purpose */
    .name        = "bad_abi",
    .description = "Should be skipped",
    .run         = run,
};
