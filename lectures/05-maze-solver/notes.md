# Lecture 05 — Notes

## DFS vs BFS, side by side

| Property                | DFS (`maze`)              | BFS (`maze_bfs`)           |
|-------------------------|---------------------------|----------------------------|
| Data structure          | call stack (implicit)     | explicit FIFO queue         |
| Finds shortest path?    | **no** — any path          | **yes** — guaranteed shortest |
| Stack depth             | O(path length)            | O(1) — constant             |
| Heap usage              | none (until our `maze_t`) | O(W*H) for queue + prev[][]  |
| Code complexity         | 6 lines of recursion       | ~25 lines of bookkeeping     |
| Risk on 10000x10000 maze| **stack overflow**         | totally fine                 |

## DFS solving the medium maze

```
#####################
#S#         #       #
#.### ####### ##### #
#.#   #     # # #   #
#.# ### ### # # # ###
#.#   #   # #   #   #
#.### ### # ### ### #
#.#   #   # #     # #
#.# ### ### # ##### #
#.#       #   #.....#
#.##### #######.###.#
#.#...# #.....#.#...#
#.#.#.###.###.#.#.###
#...#.....#  ...#..E#
#####################
```

You can see the recursive backtracking left a clean path of `.`s. DFS
explored other branches too (we tracked them in `visited[][] == 2`, not
shown).

## Why the explicit queue?

A FIFO queue is just an array with a "head" and "tail" index. When you
enqueue, write at `tail++`. When you dequeue, read from `head++`. The
"queue is empty" test is `head == tail`.

```c
size_t cap = W*H + 1;
int *qx = malloc(cap * sizeof *qx);
int *qy = malloc(cap * sizeof *qy);
size_t head=0, tail=0;
qx[tail]=sx; qy[tail]=sy; tail++;

while (head < tail) {
    int x = qx[head]; int y = qy[head]; head++;
    // explore neighbours, enqueue unvisited ones
}
```

That's it. No linked list, no `struct queue { head, tail, capacity }`. The
queue is just two indices into an array. **This is the same data structure
the OS scheduler uses for runnable tasks.**

## Reconstruct the path

We don't store the path inside each queue entry (would blow memory). We
store one byte per cell — the direction we came FROM — and walk backwards
from E to S at the end. Memory: one byte per cell, same as `visited[][]`.

## The stack overflow demo

On Linux, `ulimit -s` controls main-thread stack size (default 8 MB).
Each DFS frame for our solver is ~48 bytes (the 4-direction loop fits in
registers but spills around the recursive call). 8 MB / 48 B ≈ 170,000
frames. A 500x500 maze has 250,000 open cells, so an unlucky DFS can
crash with:

```
$ ulimit -s 1024   # 1 MB stack
$ ./maze huge_maze.txt
Segmentation fault (core dumped)
```

That's the moral: **never recurse on user-controlled depth**. Use an
explicit stack (and at that point, BFS is just as easy).

## A bonus: ASan reports the recursion stack

Sanitizers can catch a stack-overflow attempt and tell you the depth and
function. Try it:

```bash
make debug
./maze.dbg mazes/big.txt
```

ASan won't fix the bug, but it gives you a *legible* report instead of a
silent segfault.

## Pixel-perfect path counting

A funny invariant: the BFS solution length and the DFS solution length on
the same maze can differ — but DFS's length is always **≥** BFS's. If you
observe `dfs_len < bfs_len`, your BFS has a bug. (See `test.sh` for the
acceptance check.)
