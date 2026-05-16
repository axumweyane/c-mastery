#!/usr/bin/env bash
# test.sh — lecture 09 acceptance test.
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

# arena selftest
./bump_alloc --selftest | tail -1 | grep -q "PASS" && ok "arena selftest" || bad "arena selftest"

# pool selftest
./pool_alloc --selftest | tail -1 | grep -q "PASS" && ok "pool selftest" || bad "pool selftest"

# benches run and produce output
note "arena bench"
out=$(./bump_alloc --bench 200000 2 2>&1)
echo "$out" | grep -q "malloc/free" && ok "arena bench has malloc line" || bad "$out"
echo "$out" | grep -q "arena"       && ok "arena bench has arena line"  || bad "$out"

# Verify arena is at least as fast as malloc (give it generous tolerance)
m=$(echo "$out" | awk '/malloc\/free/  {print $2}')
a=$(echo "$out" | awk '/arena:/         {print $2}')
awk -v m="$m" -v a="$a" 'BEGIN{exit !(a <= m * 1.5)}' && ok "arena <= 1.5x malloc time ($a vs $m)" || bad "arena bench order: arena=$a malloc=$m"

note "pool bench"
out=$(./pool_alloc --bench 100000 2 2>&1)
echo "$out" | grep -q "malloc/free" && ok "pool bench has malloc line" || bad "$out"
echo "$out" | grep -q "pool:"       && ok "pool bench has pool line"   || bad "$out"

# error rc
check_rc(){ local d=$1 e=$2; shift 2; set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e; [[ $rc -eq $e ]] && ok "$d rc=$rc" || bad "$d expected $e got $rc"; }
check_rc "bump_alloc: no args"      1 ./bump_alloc
check_rc "pool_alloc: no args"      1 ./pool_alloc
check_rc "bump bad bench N"         1 ./bump_alloc --bench 0
check_rc "pool bad bench N"         1 ./pool_alloc --bench -1
check_rc "unknown subcommand"       1 ./bump_alloc --foo

# sanitizers
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./bump_alloc.dbg --selftest >/dev/null && ok "ASan arena selftest" || bad "ASan arena"
./bump_alloc.dbg --bench 5000 2 >/dev/null 2>&1 && ok "ASan arena bench" || bad "ASan arena bench"
./pool_alloc.dbg --selftest >/dev/null && ok "ASan pool selftest" || bad "ASan pool"
./pool_alloc.dbg --bench 5000 2 >/dev/null 2>&1 && ok "ASan pool bench"  || bad "ASan pool bench"

# valgrind
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
