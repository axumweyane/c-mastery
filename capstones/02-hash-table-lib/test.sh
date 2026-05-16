#!/usr/bin/env bash
# test.sh — capstone 02 acceptance test.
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

# artifacts
[[ -f build/libkht.a ]]            && ok "static lib"      || bad "no .a"
[[ -f build/libkht.so.1.0.0 ]]     && ok ".so present"     || bad "no .so"
[[ -L build/libkht.so.1 ]]         && ok "soname symlink"  || bad "no soname link"
[[ -L build/libkht.so ]]           && ok "linker symlink"  || bad "no linker link"
readelf -d build/libkht.so.1.0.0 | grep -q "SONAME.*libkht.so.1" && ok "SONAME correct" || bad "SONAME wrong"

# tests
out=$(make -s test 2>&1)
echo "$out" | tail -1 | grep -q "PASS" && ok "all unit tests pass" || { bad "tests:"; echo "$out"; }

# bench: just check it runs and produces both impl lines
out=$(make -s bench 2>&1)
echo "$out" | grep -q "kht_str"      && ok "bench kht_str line"      || bad "bench: $out"
echo "$out" | grep -q "list-buckets" && ok "bench list-buckets line" || bad "bench"
echo "$out" | grep -q "hsearch_r"    && ok "bench hsearch_r line"    || bad "bench"

# Performance sanity: kht_str lookup should be at least as fast as
# list-buckets (often 2-5x faster, but allow generous slack for noisy CI).
k_lookup=$(echo "$out" | awk '/^  kht_str/ {print $3}')
ll_lookup=$(echo "$out" | awk '/^  list-buckets/ {print $3}')
if [[ -n "$k_lookup" && -n "$ll_lookup" ]]; then
    if awk -v k="$k_lookup" -v l="$ll_lookup" 'BEGIN{exit !(k < l * 2)}'; then
        ok "kht_str lookup < 2x list-buckets ($k_lookup vs $ll_lookup)"
    else
        bad "kht_str lookup too slow: $k_lookup vs $ll_lookup"
    fi
fi

# Sanitizers
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
build/test_kht.dbg | tail -1 | grep -q "PASS" && ok "ASan tests pass" || bad "ASan tests"

# Valgrind
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

rm -f build.log vg.log

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
