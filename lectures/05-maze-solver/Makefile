# Lecture 05 — Maze Solver

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

BINS    = maze maze_bfs
DBGBINS = maze.dbg maze_bfs.dbg
ASMS    = maze.s

.PHONY: all debug valgrind asm clean

all: $(BINS)

maze: maze.c
	$(CC) $(CFLAGS) $< -o $@

maze_bfs: challenge.c
	$(CC) $(CFLAGS) $< -o $@

debug: $(DBGBINS)

maze.dbg: maze.c
	$(CC) $(DBGFLAGS) $< -o $@

maze_bfs.dbg: challenge.c
	$(CC) $(DBGFLAGS) $< -o $@

valgrind: $(BINS)
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./maze     mazes/tiny.txt   >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./maze     mazes/medium.txt >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./maze_bfs mazes/tiny.txt   >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./maze_bfs mazes/medium.txt >/dev/null
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all ./maze_bfs mazes/big.txt    >/dev/null

asm: $(ASMS)

%.s: %.c
	$(CC) $(CFLAGS) -S -masm=intel -fno-asynchronous-unwind-tables -fno-verbose-asm $< -o $@

clean:
	rm -f $(BINS) $(DBGBINS) $(ASMS) core core.* vgcore.*
