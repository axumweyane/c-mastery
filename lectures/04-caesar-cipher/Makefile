# Lecture 04 — Caesar Cipher

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
LDLIBS    = -lm

BINS    = caesar caesar_break
DBGBINS = caesar.dbg caesar_break.dbg
ASMS    = caesar.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

caesar: caesar.c
	$(CC) $(CFLAGS) $< -o $@

caesar_break: challenge.c
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

debug: $(DBGBINS)

caesar.dbg: caesar.c
	$(CC) $(DBGFLAGS) $< -o $@

caesar_break.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@ $(LDLIBS)

valgrind: $(BINS)
	echo "Hello, World!" | valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./caesar -e -k 3
	echo "Khoor, Zruog!" | valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./caesar -d -k 3
	echo "Khoor, Zruog! Wkh txlfn eurzq ira mxpsv ryhu wkh odcb grj. Lw zdv ehvw ri wlphv lw zdv zruvw ri wlphv." | \
	    valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./caesar_break >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
