# Lecture 01 — Hello, World
#
# Targets:
#   make         release build (strict warnings, -O2, no sanitizers)
#   make debug   sanitizer build (ASan + UBSan, -O1, -g)
#   make valgrind run valgrind against the release binary
#   make asm     emit Intel-syntax .s files
#   make stages  run the 4-stage compilation pipeline by hand
#   make clean   remove build artifacts

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined \
            -fno-omit-frame-pointer

# Programs we build
BINS      = hello challenge hello_nostdlib
DBGBINS   = hello.dbg challenge.dbg
ASMS      = hello.s challenge.s

.PHONY: all debug valgrind asm stages clean run

all: $(BINS)

hello: hello.c
	$(CC) $(CFLAGS) $< -o $@

challenge: challenge.c
	$(CC) $(CFLAGS) $< -o $@

# Freestanding-ish: no libc, no startup files, no stack protector
# (which would call __stack_chk_fail from libc), no PIE.
hello_nostdlib: hello_nostdlib.c
	$(CC) $(STD) -O2 -Wall -Wextra -Wpedantic \
	    -nostdlib -nostartfiles -static -fno-stack-protector \
	    -fno-asynchronous-unwind-tables -fno-pie -no-pie \
	    $< -o $@

# --- debug (sanitizers) ---
# Sanitizers can't be combined with -nostdlib so we only sanitize hello/challenge.
debug: $(DBGBINS)

hello.dbg: hello.c
	$(CC) $(DBGFLAGS) $< -o $@

challenge.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

# --- valgrind ---
valgrind: hello challenge
	@echo "=== valgrind: hello ==="
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./hello
	@echo "=== valgrind: challenge (no args) ==="
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./challenge
	@echo "=== valgrind: challenge Alice ==="
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./challenge Alice

# --- asm ---
asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

# --- 4-stage compilation pipeline demo ---
stages:
	@echo "[1/4] preprocess: hello.c -> hello.i"
	$(CC) -E hello.c -o hello.i
	@echo "[2/4] compile:    hello.i -> hello.s (Intel syntax)"
	$(CC) -S -masm=intel hello.i -o hello.s
	@echo "[3/4] assemble:   hello.s -> hello.o"
	$(CC) -c hello.s -o hello.o
	@echo "[4/4] link:       hello.o -> hello.stages"
	$(CC) hello.o -o hello.stages
	@echo "Done. Try: ./hello.stages"

run: hello
	./hello

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) \
	      hello.i hello.o hello.stages \
	      *.dSYM core core.* vgcore.*
