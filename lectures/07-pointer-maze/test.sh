#!/usr/bin/env bash
# test.sh — lecture 07 acceptance test.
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

# pmaze: walkthrough output checks
out=$(./pmaze)
echo "$out" | grep -q "a=1 b=2  (expected a=1 b=2"  && ok "swap by value unchanged" || bad "swap by value: $out"
echo "$out" | grep -q "a=2 b=1  (expected a=2 b=1"  && ok "swap by ptr works"       || bad "swap by ptr"
echo "$out" | grep -q "ints  a=2 b=1"               && ok "macro swaps ints"        || bad "macro int"
echo "$out" | grep -q "dbls  x=2.5 y=1.5"           && ok "macro swaps doubles"     || bad "macro dbl"
echo "$out" | grep -q "strs  s=beta t=alpha"        && ok "macro swaps strings"     || bad "macro str"
echo "$out" | grep -q "x is still 5"                && ok "pointer crossword"       || bad "crossword"

# mcpy correctness
./mcpy --test | grep -q "PASS" && ok "memcpy --test passes" || bad "memcpy --test failed"

# tiny bench just to make sure it runs and reports GB/s
out=$(./mcpy --bench 4 2>&1)
echo "$out" | grep -q "byte"  && ok "bench byte"  || bad "bench byte missing"
echo "$out" | grep -q "word"  && ok "bench word"  || bad "bench word missing"
echo "$out" | grep -q "libc"  && ok "bench libc"  || bad "bench libc missing"

# rc / usage
check_rc(){ local d=$1 e=$2; shift 2; set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e; [[ $rc -eq $e ]] && ok "$d rc=$rc" || bad "$d expected $e got $rc"; }
check_rc "no args"           1 ./mcpy
check_rc "unknown flag"      1 ./mcpy --xyz
check_rc "bench MB=0"        1 ./mcpy --bench 0

# sanitizers
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./pmaze.dbg >/dev/null && ok "ASan pmaze" || bad "ASan pmaze"
./mcpy.dbg --test >/dev/null && ok "ASan mcpy --test" || bad "ASan mcpy"
./mcpy.dbg --bench 2 >/dev/null 2>&1 && ok "ASan mcpy --bench" || bad "ASan bench"

# valgrind
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
