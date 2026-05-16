# Lecture 02 — Unit Converter

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined \
            -fno-omit-frame-pointer
LDLIBS    = -lm

BINS    = convert convert_repl
DBGBINS = convert.dbg convert_repl.dbg
ASMS    = convert.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

convert: convert.c
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

convert_repl: challenge.c
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

debug: $(DBGBINS)

convert.dbg: convert.c
	$(CC) $(DBGFLAGS) $< -o $@ $(LDLIBS)

convert_repl.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@ $(LDLIBS)

valgrind: convert
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./convert 100 c f
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./convert 5 km mi
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./convert --list
	@echo 'echo "10 ft m" | valgrind --leak-check=full ./convert_repl'
	echo '10 ft m' | valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./convert_repl >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
