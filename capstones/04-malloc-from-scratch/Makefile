# Capstone 04 — libkmalloc

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
# Sanitizers and a custom allocator do NOT play well together: ASan
# interposes malloc, our libkmalloc also wants to. For the .dbg build we
# build WITHOUT the libc shim; we just exercise the kmalloc API.
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BUILD = build

.PHONY: all debug clean test bench preload-test

all: $(BUILD)/libkmalloc.a $(BUILD)/libkmalloc.so $(BUILD)/test_kmalloc $(BUILD)/bench

$(BUILD):
	mkdir -p $(BUILD)

# Static lib: just our kmalloc/kfree (no libc shim names).
$(BUILD)/kmalloc.o: src/kmalloc.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/libkmalloc.a: $(BUILD)/kmalloc.o
	$(AR) rcs $@ $<

# Shared lib WITH libc shim: malloc/free/calloc/realloc resolve to ours.
$(BUILD)/kmalloc.pic.o: src/kmalloc.c | $(BUILD)
	$(CC) $(CFLAGS) -fPIC -DKMALLOC_LIBC_SHIM -c $< -o $@

$(BUILD)/libkmalloc.so: $(BUILD)/kmalloc.pic.o
	$(CC) -shared -Wl,-soname,libkmalloc.so -o $@ $<

# Tests link against the static lib.
$(BUILD)/test_kmalloc: tests/test_kmalloc.c $(BUILD)/libkmalloc.a
	$(CC) $(CFLAGS) tests/test_kmalloc.c $(BUILD)/libkmalloc.a -lpthread -o $@

test: $(BUILD)/test_kmalloc
	$(BUILD)/test_kmalloc

# Bench links against static lib + libdl.
$(BUILD)/bench: bench/bench.c $(BUILD)/libkmalloc.a
	$(CC) $(CFLAGS) bench/bench.c $(BUILD)/libkmalloc.a -lpthread -ldl -o $@

bench: $(BUILD)/bench
	$(BUILD)/bench

# Sanitizer build of the test (does NOT use the libc shim).
debug: $(BUILD)/test_kmalloc.dbg

$(BUILD)/test_kmalloc.dbg: tests/test_kmalloc.c src/kmalloc.c | $(BUILD)
	$(CC) $(DBGFLAGS) tests/test_kmalloc.c src/kmalloc.c -lpthread -o $@

clean:
	rm -rf $(BUILD)
	rm -f core core.* vgcore.*
