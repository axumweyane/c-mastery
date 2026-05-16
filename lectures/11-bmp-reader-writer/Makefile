# Lecture 11 — BMP Reader/Writer

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = bmp bmp_mmap
DBGBINS = bmp.dbg bmp_mmap.dbg
ASMS    = bmp.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

bmp: bmp.c
	$(CC) $(CFLAGS) $< -o $@

bmp_mmap: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

bmp.dbg: bmp.c
	$(CC) $(DBGFLAGS) $< -o $@

bmp_mmap.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS)
	./bmp make_pattern /tmp/vg.bmp 32 32
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bmp grayscale /tmp/vg.bmp /tmp/vg2.bmp
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bmp_mmap grayscale /tmp/vg.bmp /tmp/vg3.bmp
	rm -f /tmp/vg.bmp /tmp/vg2.bmp /tmp/vg3.bmp

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) *.bmp core core.* vgcore.*
