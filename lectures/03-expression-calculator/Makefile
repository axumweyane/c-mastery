# Lecture 03 — Expression Calculator

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
LDLIBS    = -lm

BINS    = calc calc_vars
DBGBINS = calc.dbg calc_vars.dbg
ASMS    = calc.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

calc: calc.c
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

calc_vars: challenge.c
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

debug: $(DBGBINS)

calc.dbg: calc.c
	$(CC) $(DBGFLAGS) $< -o $@ $(LDLIBS)

calc_vars.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@ $(LDLIBS)

valgrind: calc calc_vars
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./calc "1+2*3"
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./calc "sin(pi/2)+sqrt(16)"
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./calc "2^3^2"
	printf 'x=10\nx*x\nquit\n' | valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./calc_vars >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
