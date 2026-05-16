# Lecture 07 — Pointer Maze

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = pmaze mcpy
DBGBINS = pmaze.dbg mcpy.dbg
ASMS    = challenge.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

pmaze: pmaze.c
	$(CC) $(CFLAGS) $< -o $@

mcpy: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

pmaze.dbg: pmaze.c
	$(CC) $(DBGFLAGS) $< -o $@

mcpy.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS)
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./pmaze >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./mcpy --test >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
