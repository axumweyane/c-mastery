# Lecture 15 — Tiny HTTP Server

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = httpd httpd_epoll
DBGBINS = httpd.dbg httpd_epoll.dbg
ASMS    = httpd.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

httpd: httpd.c
	$(CC) $(CFLAGS) $< -o $@

httpd_epoll: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

httpd.dbg: httpd.c
	$(CC) $(DBGFLAGS) $< -o $@

httpd_epoll.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

# Valgrind is run via test.sh because we need to fork the server.

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
