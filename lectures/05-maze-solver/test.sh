#!/usr/bin/env bash
# test.sh — lecture 05 acceptance test.
set -euo pipefail
cd "$(dirname "$0")"

PASS=0; FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

make -s clean
note "release build"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] || { bad "warnings:"; cat build.log; exit 1; }
ok "release build clean"

# Ensure mazes are present (big.txt was already generated; regenerate to keep tests reproducible)
mazes/gen_big.sh >/dev/null

solved_has_path() {  # solved_has_path "path/to/solver" "path/to/maze"
    local solver=$1 maze=$2
    local out
    out=$("$solver" "$maze" 2>/dev/null) || return 1
    if grep -q '\.' <<<"$out"; then return 0; fi
    if grep -qE 'S\s*E|SE' <<<"$out"; then return 0; fi  # adjacent S-E
    return 1
}

note "DFS solver (./maze)"
solved_has_path ./maze mazes/tiny.txt   && ok "dfs tiny"   || bad "dfs tiny"
solved_has_path ./maze mazes/medium.txt && ok "dfs medium" || bad "dfs medium"

# unsolvable -> rc 3
set +e; ./maze mazes/unsolvable.txt >/dev/null 2>&1; rc=$?; set -e
[[ $rc -eq 3 ]] && ok "dfs unsolvable rc=3" || bad "dfs unsolvable rc=$rc"

note "BFS solver (./maze_bfs)"
solved_has_path ./maze_bfs mazes/tiny.txt   && ok "bfs tiny"   || bad "bfs tiny"
solved_has_path ./maze_bfs mazes/medium.txt && ok "bfs medium" || bad "bfs medium"
solved_has_path ./maze_bfs mazes/big.txt    && ok "bfs big"    || bad "bfs big"

set +e; ./maze_bfs mazes/unsolvable.txt >/dev/null 2>&1; rc=$?; set -e
[[ $rc -eq 3 ]] && ok "bfs unsolvable rc=3" || bad "bfs unsolvable rc=$rc"

# BFS reports step count
out=$(./maze_bfs mazes/tiny.txt 2>&1 >/dev/null)
echo "$out" | grep -qE 'shortest path: [0-9]+ steps' && ok "bfs reports step count" || bad "bfs steps: $out"

# Sanity: BFS path length <= DFS path length on medium (BFS is shortest)
dfs_dots=$(./maze     mazes/medium.txt | tr -cd '.' | wc -c)
bfs_dots=$(./maze_bfs mazes/medium.txt | tr -cd '.' | wc -c)
[[ $bfs_dots -le $dfs_dots ]] && ok "bfs<=dfs path length on medium ($bfs_dots <= $dfs_dots)" \
                              || bad "bfs $bfs_dots > dfs $dfs_dots (impossible)"

# stdin input
out=$(./maze < mazes/tiny.txt)
echo "$out" | grep -q '\.' && ok "dfs reads stdin" || bad "dfs stdin"
out=$(./maze_bfs < mazes/tiny.txt)
echo "$out" | grep -q '\.' && ok "bfs reads stdin" || bad "bfs stdin"

# Malformed input
echo -e "##\n## ragged\n#" | ./maze >/dev/null 2>&1 && bad "should reject ragged" || ok "rejects ragged"
echo -e "###\n#  \n###" | ./maze >/dev/null 2>&1 && bad "should reject missing S/E" || ok "rejects missing S/E"

# --- sanitizers ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./maze.dbg mazes/medium.txt >/dev/null   && ok "ASan dfs medium ok" || bad "ASan dfs medium"
./maze_bfs.dbg mazes/big.txt >/dev/null  && ok "ASan bfs big ok"    || bad "ASan bfs big"

# --- valgrind ---
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
