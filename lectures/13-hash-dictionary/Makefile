# Lecture 13 — Hash Dictionary / Spell Checker

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = spellcheck spellcheck_top
DBGBINS = spellcheck.dbg spellcheck_top.dbg
ASMS    = dict.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

spellcheck: dict.c
	$(CC) $(CFLAGS) $< -o $@

spellcheck_top: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

spellcheck.dbg: dict.c
	$(CC) $(DBGFLAGS) $< -o $@

spellcheck_top.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS) sample.txt
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./spellcheck < sample.txt >/dev/null

sample.txt:
	echo "the qiuck brown fox" > sample.txt

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) sample.txt core core.* vgcore.*
