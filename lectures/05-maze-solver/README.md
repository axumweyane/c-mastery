# Lecture 05 — Maze Solver (recursive DFS, then iterative BFS)

## Goal

1. Read an ASCII maze from a file (or stdin):
   ```
   #####################
   #S#       #         #
   # # ##### # # ##### #
   #   #   # # # #     #
   ### ### # ### ### # #
   #   # #   #     # # #
   # # # ### ##### # # #
   # # # # #   # # #   #
   # # # # ### # # ### #
   # # # # #     #     #
   # # # # # ######### #
   #   # # #         # #
   ### ### ######### # #
   #                 #E#
   #####################
   ```
   `#` = wall, ` ` (space) = open, `S` = start, `E` = end.

2. Solve it **two ways** and observe the difference:
   - **Recursive DFS** — elegant, but stack depth grows with maze size.
     Stack overflow becomes a real risk on big mazes!
   - **Iterative BFS** — uses an explicit FIFO queue. Finds the
     **shortest** path. Cannot stack overflow.

3. Render the solution path with `.` characters.

## Recommended viewing

- **Jacob Sorber — "Iterative vs recursive (and stack overflow)"**
  <https://www.youtube.com/watch?v=7t9d2x9pXWg>
- **Computerphile — "Breadth-first search"** <https://www.youtube.com/watch?v=oDqjPvD54Ss>
- **CS50 — Week 5 (queues, stacks)**.

## Files

| File          | Role                                                                |
|---------------|---------------------------------------------------------------------|
| `maze.c`      | Solves with recursive DFS. Pretty but stack-bound.                  |
| `challenge.c` | Solves with iterative BFS (FIFO queue) — yields **shortest** path.  |
| `mazes/`      | Sample inputs: tiny, medium, large, unsolvable                      |
| `Makefile`    | Strict warnings, ASan, valgrind, asm                                |
| `test.sh`     | Solver correctness + edge cases                                     |
| `notes.md`    | Asm + DFS-vs-BFS observations + reach-back from a giant maze        |

## Usage

```bash
./maze mazes/medium.txt           # DFS, prints any path
./maze_bfs mazes/medium.txt       # BFS, prints SHORTEST path
./maze mazes/unsolvable.txt       # -> "no path"
```

## On the giant maze

`mazes/big.txt` is 99x99. Try:

```bash
./maze     mazes/big.txt   # DFS may stack overflow — see notes.md
./maze_bfs mazes/big.txt   # BFS solves it instantly
```

This is the lecture's point: **recursion is not free**.

## Build / test

```bash
make
./test.sh
```
