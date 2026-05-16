# Lecture 06 — Word Frequency

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = wordfreq wordfreq_sample
DBGBINS = wordfreq.dbg wordfreq_sample.dbg
ASMS    = wordfreq.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

wordfreq: wordfreq.c
	$(CC) $(CFLAGS) $< -o $@

wordfreq_sample: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

wordfreq.dbg: wordfreq.c
	$(CC) $(DBGFLAGS) $< -o $@

wordfreq_sample.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS) sample.txt
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./wordfreq -n 10 sample.txt >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./wordfreq_sample -n 10 --seed 1 sample.txt >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) sample.txt core core.* vgcore.*
