#!/usr/bin/env bash
# Generate a deterministic 51x51 maze using DFS-with-backtracking. Output: big.txt
# Determinism: srand $RANDOM_SEED so test.sh always produces the same maze.
set -euo pipefail

cd "$(dirname "$0")"

# Use awk for the heavy lifting — keeps this self-contained.
awk -v W=25 -v H=25 -v seed=42 'BEGIN{
  srand(seed);
  # grid of cells (W*H), cells are open spaces, walls between them are also cells in a 2x+1 grid
  GW = W*2+1; GH = H*2+1;
  for (y=0;y<GH;y++) for (x=0;x<GW;x++) g[y,x]="#";

  # iterative DFS
  sx=1; sy=1;
  g[sy,sx]=" ";
  st_n = 0;
  push(sx, sy);

  while (st_n > 0) {
    cx = stx[st_n-1]; cy = sty[st_n-1];
    # collect unvisited neighbours (2 apart)
    nn = 0;
    if (cy >= 3   && g[cy-2,cx] == "#") { dirs[nn,1]=0; dirs[nn,2]=-1; nn++ }
    if (cy+2 < GH && g[cy+2,cx] == "#") { dirs[nn,1]=0; dirs[nn,2]= 1; nn++ }
    if (cx >= 3   && g[cy,cx-2] == "#") { dirs[nn,1]=-1; dirs[nn,2]=0; nn++ }
    if (cx+2 < GW && g[cy,cx+2] == "#") { dirs[nn,1]= 1; dirs[nn,2]=0; nn++ }
    if (nn == 0) { st_n--; continue; }
    k = int(rand()*nn);
    dx = dirs[k,1]; dy = dirs[k,2];
    g[cy+dy, cx+dx] = " ";
    g[cy+2*dy, cx+2*dx] = " ";
    push(cx+2*dx, cy+2*dy);
  }

  # plant S in top-left open cell, E in bottom-right open cell
  g[1,1] = "S";
  g[GH-2, GW-2] = "E";

  for (y=0; y<GH; y++) {
    line = "";
    for (x=0; x<GW; x++) line = line g[y,x];
    print line;
  }
}
function push(x,y){ stx[st_n] = x; sty[st_n] = y; st_n++ }
' > big.txt

echo "wrote $(wc -l < big.txt) lines x $(awk 'NR==1{print length($0); exit}' big.txt) cols"
