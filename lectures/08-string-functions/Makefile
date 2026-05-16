# Lecture 08 — String Functions

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = strings utf8_count
DBGBINS = strings.dbg utf8_count.dbg
ASMS    = strings.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

strings: strings.c
	$(CC) $(CFLAGS) $< -o $@

utf8_count: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

strings.dbg: strings.c
	$(CC) $(DBGFLAGS) $< -o $@

utf8_count.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS)
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./strings --selftest >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./strings --fuzz 1000 >/dev/null
	echo "café résumé naïve 日本語" | valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./utf8_count >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
