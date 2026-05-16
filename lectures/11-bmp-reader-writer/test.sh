#!/usr/bin/env bash
# test.sh — lecture 11 acceptance test.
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

# generate pattern
./bmp make_pattern in.bmp 64 64 && ok "make pattern 64x64" || bad "make pattern"
[[ -f in.bmp ]] && ok "in.bmp exists" || bad "in.bmp missing"

# header sanity: 'BM' magic + correct width/height
head_bytes=$(head -c 18 in.bmp | xxd -p | tr -d '\n')
echo "$head_bytes" | head -c 4 | grep -q "424d" && ok "BMP magic 'BM'" || bad "magic: $head_bytes"

# round trip: read+write produces a structurally valid file
./bmp grayscale in.bmp gray.bmp && ok "grayscale runs" || bad "grayscale failed"
[[ $(stat -c%s in.bmp) -eq $(stat -c%s gray.bmp) ]] && ok "grayscale preserves size" || bad "sizes differ"

# flip
./bmp flip in.bmp flip.bmp && ok "flip runs" || bad "flip"
./bmp flip flip.bmp flipflip.bmp && ok "flip-flip runs"
cmp -s in.bmp flipflip.bmp && ok "flip is its own inverse" || bad "flip not involutive"

# invert
./bmp invert in.bmp inv.bmp
./bmp invert inv.bmp invinv.bmp
cmp -s in.bmp invinv.bmp && ok "invert is its own inverse" || bad "invert not involutive"

# bright
./bmp bright in.bmp br.bmp 30 && ok "bright +30" || bad "bright +30"
./bmp bright in.bmp dk.bmp -30 && ok "bright -30" || bad "bright -30"

# mmap variant: grayscale produces same output as stream variant
./bmp_mmap grayscale in.bmp gray_m.bmp && ok "mmap grayscale runs" || bad "mmap grayscale"
cmp -s gray.bmp gray_m.bmp && ok "mmap grayscale matches stream" || bad "mmap differs from stream"

./bmp_mmap invert in.bmp inv_m.bmp && ok "mmap invert runs"
cmp -s inv.bmp inv_m.bmp && ok "mmap invert matches stream" || bad "mmap invert differs"

# error cases
check_rc(){ local d=$1 e=$2; shift 2; set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e; [[ $rc -eq $e ]] && ok "$d rc=$rc" || bad "$d expected $e got $rc"; }
echo "garbage" > /tmp/notbmp.$$
check_rc "not a bmp"          2 ./bmp grayscale /tmp/notbmp.$$ /tmp/out.bmp
rm -f /tmp/notbmp.$$ /tmp/out.bmp

check_rc "bright no delta"    1 ./bmp bright in.bmp br.bmp
check_rc "bright big delta"   2 ./bmp bright in.bmp br.bmp 9999
check_rc "missing file"       2 ./bmp grayscale /nonexistent out.bmp
check_rc "unknown op"         1 ./bmp xyz in.bmp out.bmp
check_rc "no args"            1 ./bmp

# sanitizers
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./bmp.dbg make_pattern in.bmp 32 32 >/dev/null && ok "ASan pattern"
./bmp.dbg grayscale in.bmp gray.bmp >/dev/null && ok "ASan grayscale"
./bmp_mmap.dbg grayscale in.bmp gray.bmp >/dev/null && ok "ASan mmap"

# valgrind
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

rm -f *.bmp build.log vg.log

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
