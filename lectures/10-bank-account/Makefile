# Lecture 10 — Bank Account

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = bank bank_verify
DBGBINS = bank.dbg bank_verify.dbg
ASMS    = bank.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

bank: bank.c
	$(CC) $(CFLAGS) $< -o $@

bank_verify: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

bank.dbg: bank.c
	$(CC) $(DBGFLAGS) $< -o $@

bank_verify.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS)
	rm -f vg-bank.log
	BANK_LOG=vg-bank.log valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bank create alice 1000
	BANK_LOG=vg-bank.log valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bank deposit alice 50
	BANK_LOG=vg-bank.log valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bank balance alice
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./bank_verify vg-bank.log
	rm -f vg-bank.log

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) bank.log test-bank.log vg-bank.log core core.* vgcore.*
