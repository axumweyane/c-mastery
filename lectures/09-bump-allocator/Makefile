# Lecture 09 — Bump/Arena + Pool Allocator

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = bump_alloc pool_alloc
DBGBINS = bump_alloc.dbg pool_alloc.dbg
ASMS    = bump_alloc.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

bump_alloc: bump_alloc.c
	$(CC) $(CFLAGS) $< -o $@

pool_alloc: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

bump_alloc.dbg: bump_alloc.c
	$(CC) $(DBGFLAGS) $< -o $@

pool_alloc.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS)
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bump_alloc --selftest >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bump_alloc --bench 1000 2 >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./pool_alloc --selftest >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./pool_alloc --bench 1000 2 >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
