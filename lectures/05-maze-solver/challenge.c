/*
 * challenge.c — solve an ASCII maze with iterative BFS.
 *
 * BFS pros:
 *   - finds the SHORTEST path (DFS finds A path, not necessarily shortest)
 *   - constant stack depth (uses an explicit queue on the heap)
 *   - O(W*H) time and space, regardless of solvability
 *
 * The queue is a ring buffer of (x, y) coordinate pairs. We also store a
 * `from` direction for each cell so we can reconstruct the path by walking
 * backwards from the end.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_W 256
#define MAX_H 256

typedef struct {
    char  grid[MAX_H][MAX_W + 1];
    int   w, h;
    int   sx, sy;
    int   ex, ey;
} maze_t;

static int load_maze(FILE *in, maze_t *m)
{
    m->w = 0; m->h = 0;
    m->sx = m->sy = m->ex = m->ey = -1;
    char line[MAX_W + 2];
    while (fgets(line, sizeof line, in)) {
        size_t L = strlen(line);
        while (L > 0 && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = '\0';
        if (L == 0) continue;
        if (L > MAX_W || m->h >= MAX_H) { fputs("maze too big\n", stderr); return -1; }
        if (m->w == 0) m->w = (int)L;
        else if ((int)L != m->w) { fputs("ragged maze\n", stderr); return -1; }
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
    if (m->sx < 0 || m->ex < 0) { fputs("missing S or E\n", stderr); return -1; }
    return 0;
}

/* directions: index 0=R, 1=D, 2=L, 3=U */
static const int DX[4] = { 1, 0, -1, 0 };
static const int DY[4] = { 0, 1, 0, -1 };

int main(int argc, char **argv)
{
    FILE *in = stdin;
    if (argc == 2) {
        in = fopen(argv[1], "rb");
        if (!in) { perror(argv[1]); return 1; }
    } else if (argc > 2) {
        fputs("usage: maze_bfs [file]\n", stderr); return 1;
    }

    maze_t *m = malloc(sizeof *m);
    if (!m) { fputs("oom\n", stderr); return 2; }
    memset(m, 0, sizeof *m);
    if (load_maze(in, m) < 0) { if (in!=stdin) fclose(in); free(m); return 2; }
    if (in != stdin) fclose(in);

    /* prev[y][x] stores the direction we CAME FROM, encoded as 1..4 (0 = unvisited). */
    char (*prev)[MAX_W] = calloc(MAX_H, MAX_W);
    if (!prev) { free(m); return 2; }

    /* Queue: 64-bit packed (y<<16 | x), simple ring buffer. */
    size_t cap = (size_t)m->w * (size_t)m->h + 1;
    int *qx = malloc(cap * sizeof *qx);
    int *qy = malloc(cap * sizeof *qy);
    if (!qx || !qy) { free(qx); free(qy); free(prev); free(m); return 2; }

    size_t head = 0, tail = 0;
    qx[tail] = m->sx; qy[tail] = m->sy; tail++;
    prev[m->sy][m->sx] = 5; /* sentinel — non-zero, distinct from 1..4 */

    int found = 0;
    while (head < tail) {
        int x = qx[head], y = qy[head]; head++;
        if (x == m->ex && y == m->ey) { found = 1; break; }
        for (int k = 0; k < 4; k++) {
            int nx = x + DX[k], ny = y + DY[k];
            if (nx < 0 || ny < 0 || nx >= m->w || ny >= m->h) continue;
            if (m->grid[ny][nx] == '#') continue;
            if (prev[ny][nx] != 0) continue;
            prev[ny][nx] = (char)(k + 1);   /* came from direction k via reverse */
            qx[tail] = nx; qy[tail] = ny; tail++;
        }
    }

    if (!found) {
        fputs("no path\n", stderr);
        free(qx); free(qy); free(prev); free(m);
        return 3;
    }

    /* Reconstruct by walking E backwards along `prev`. */
    char (*on_path)[MAX_W] = calloc(MAX_H, MAX_W);
    if (!on_path) { free(qx); free(qy); free(prev); free(m); return 2; }
    int cx = m->ex, cy = m->ey;
    int steps = 0;
    while (!(cx == m->sx && cy == m->sy)) {
        on_path[cy][cx] = 1;
        int k = prev[cy][cx] - 1;
        if (k < 0 || k > 3) { fputs("reconstruction failed\n", stderr); break; }
        cx -= DX[k]; cy -= DY[k];
        steps++;
    }
    on_path[m->sy][m->sx] = 1;

    for (int y = 0; y < m->h; y++) {
        for (int x = 0; x < m->w; x++) {
            char c = m->grid[y][x];
            if (on_path[y][x] && c != 'S' && c != 'E') c = '.';
            putchar(c);
        }
        putchar('\n');
    }
    fprintf(stderr, "shortest path: %d steps\n", steps);

    free(on_path);
    free(qx); free(qy); free(prev); free(m);
    return 0;
}
