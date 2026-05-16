/*
 * maze.c — solve an ASCII maze with recursive depth-first search.
 *
 * Read maze from argv[1] (or stdin if absent). Walls are '#', open is ' ',
 * start is 'S', end is 'E'. Print the maze with the solution path drawn in
 * '.', or "no path" to stderr.
 *
 * Recursion depth is proportional to the path length. For pathological
 * mazes that's up to W*H deep — Linux's default stack is 8 MB, which gives
 * us ~250k frames at ~32 bytes/frame, which is plenty for a 100x100 maze
 * but NOT for a 1000x1000 one. See challenge.c (BFS) for the scalable
 * version.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_W 256
#define MAX_H 256

typedef struct {
    char  grid[MAX_H][MAX_W + 1];  /* one extra byte for the NUL */
    int   w, h;
    int   sx, sy;
    int   ex, ey;
} maze_t;

/* visited[y][x]: 0 unseen, 1 on current path, 2 dead end */
static char visited[MAX_H][MAX_W];

/* Read maze from `in`. Return 0 on success, -1 on error. */
static int load_maze(FILE *in, maze_t *m)
{
    m->w = 0;
    m->h = 0;
    m->sx = m->sy = m->ex = m->ey = -1;

    char line[MAX_W + 2];
    while (fgets(line, sizeof line, in)) {
        size_t L = strlen(line);
        while (L > 0 && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = '\0';
        if (L == 0) continue;  /* skip blank lines */
        if (L > MAX_W) {
            fprintf(stderr, "maze row %d too wide (%zu cols)\n", m->h, L);
            return -1;
        }
        if (m->h >= MAX_H) {
            fprintf(stderr, "maze too tall\n");
            return -1;
        }
        if (m->w == 0) m->w = (int)L;
        else if ((int)L != m->w) {
            fprintf(stderr, "ragged maze: row %d has %zu cols, expected %d\n",
                    m->h, L, m->w);
            return -1;
        }
        for (size_t i = 0; i < L; i++) {
            char c = line[i];
            if (c == 'S') { m->sx = (int)i; m->sy = m->h; }
            if (c == 'E') { m->ex = (int)i; m->ey = m->h; }
            m->grid[m->h][i] = c;
        }
        m->grid[m->h][L] = '\0';
        m->h++;
    }
    if (ferror(in)) { perror("read"); return -1; }
    if (m->sx < 0) { fputs("no start ('S')\n", stderr); return -1; }
    if (m->ex < 0) { fputs("no end ('E')\n", stderr);   return -1; }
    return 0;
}

/* Recursive DFS. Returns 1 if a path was found and visited[][]==1 along it. */
static int dfs(maze_t *m, int x, int y)
{
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) return 0;
    if (m->grid[y][x] == '#') return 0;
    if (visited[y][x]) return 0;

    visited[y][x] = 1;

    if (x == m->ex && y == m->ey) return 1;

    /* Explore in 4 directions. Order matters for which path you find first;
     * try right, down, left, up — somewhat arbitrary. */
    static const int dx[4] = { 1, 0, -1, 0 };
    static const int dy[4] = { 0, 1, 0, -1 };
    for (int k = 0; k < 4; k++) {
        if (dfs(m, x + dx[k], y + dy[k])) return 1;
    }
    visited[y][x] = 2;  /* dead end — keep marked, don't re-explore */
    return 0;
}

static void print_solution(const maze_t *m)
{
    for (int y = 0; y < m->h; y++) {
        for (int x = 0; x < m->w; x++) {
            char c = m->grid[y][x];
            if (visited[y][x] == 1 && c != 'S' && c != 'E') c = '.';
            putchar(c);
        }
        putchar('\n');
    }
}

int main(int argc, char **argv)
{
    FILE *in = stdin;
    if (argc == 2) {
        in = fopen(argv[1], "rb");
        if (!in) { perror(argv[1]); return 1; }
    } else if (argc > 2) {
        fputs("usage: maze [file]\n", stderr);
        return 1;
    }

    /* The maze is large (~256KB). We allocate on the heap to avoid a giant
     * stack frame and to play nicely with sanitizers. */
    maze_t *m = malloc(sizeof *m);
    if (!m) { fputs("oom\n", stderr); return 2; }
    memset(m, 0, sizeof *m);

    int rc = load_maze(in, m);
    if (in != stdin) fclose(in);
    if (rc < 0) { free(m); return 2; }

    memset(visited, 0, sizeof visited);

    if (!dfs(m, m->sx, m->sy)) {
        fputs("no path\n", stderr);
        free(m);
        return 3;
    }
    print_solution(m);
    free(m);
    return 0;
}
