# Lecture 12 — Plugin Loader

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

# -rdynamic so plugins can resolve back into host symbols if needed
# -ldl  link with libdl for dlopen/dlsym
HOST_LDFLAGS  = -rdynamic
HOST_LDLIBS   = -ldl

PLUGIN_CFLAGS = $(STD) $(WARN) -O2 -g -fPIC
PLUGIN_LDFLAGS= -shared

PLUGIN_SRCS = plugins/upper.c plugins/reverse.c plugins/word_count.c plugins/bad_abi.c
PLUGIN_SOS  = $(PLUGIN_SRCS:.c=.so)

.PHONY: all debug valgrind asm clean

all: host host_chain $(PLUGIN_SOS)

host: host.c plugin_iface.h
	$(CC) $(CFLAGS) $(HOST_LDFLAGS) $< -o $@ $(HOST_LDLIBS)

host_chain: challenge.c plugin_iface.h
	$(CC) $(CFLAGS) $(HOST_LDFLAGS) $< -o $@ $(HOST_LDLIBS)

plugins/%.so: plugins/%.c plugin_iface.h
	$(CC) $(PLUGIN_CFLAGS) $(PLUGIN_LDFLAGS) $< -o $@

# Debug builds. We don't sanitize plugins -- mixing sanitizers across the
# dlopen boundary is fragile. Only sanitize the host.
debug: host.dbg host_chain.dbg $(PLUGIN_SOS)

host.dbg: host.c plugin_iface.h
	$(CC) $(DBGFLAGS) $(HOST_LDFLAGS) $< -o $@ $(HOST_LDLIBS)

host_chain.dbg: challenge.c plugin_iface.h
	$(CC) $(DBGFLAGS) $(HOST_LDFLAGS) $< -o $@ $(HOST_LDLIBS)

valgrind: all
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=definite ./host --list >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=definite ./host run upper hello world >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=definite ./host_chain hello world >/dev/null

asm:
	$(CC) $(CFLAGS) -S -masm=intel host.c -o host.s

clean:
	rm -f host host.dbg host_chain host_chain.dbg host.s
	rm -f plugins/*.so
	rm -f core core.* vgcore.*
