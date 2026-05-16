#!/usr/bin/env bash
# test.sh — lecture 04 acceptance test.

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

# --- encrypt ---
out=$(echo "Hello, World!" | ./caesar -e -k 3)
[[ "$out" == "Khoor, Zruog!" ]] && ok "encrypt k=3" || bad "encrypt k=3: $out"

out=$(echo "abc XYZ" | ./caesar -e -k 1)
[[ "$out" == "bcd YZA" ]] && ok "wraparound z->a" || bad "wraparound: $out"

out=$(echo "abc" | ./caesar -e -k 0)
[[ "$out" == "abc" ]] && ok "k=0 identity" || bad "k=0: $out"

out=$(echo "abc" | ./caesar -e -k 26)
[[ "$out" == "abc" ]] && ok "k=26 identity" || bad "k=26: $out"

out=$(echo "Hello" | ./caesar -e -k 13 | ./caesar -e -k 13)
[[ "$out" == "Hello" ]] && ok "rot13 is involutive" || bad "rot13: $out"

# punctuation preserved
out=$(echo 'Hello, World! 12345 #@!' | ./caesar -e -k 5)
[[ "$out" == "Mjqqt, Btwqi! 12345 #@!" ]] && ok "punctuation preserved" || bad "punct: $out"

# negative key
out=$(echo "khoor" | ./caesar -e -k -3)
[[ "$out" == "hello" ]] && ok "negative key" || bad "neg key: $out"

# very large key (mod 26)
out=$(echo "hello" | ./caesar -e -k 29)
[[ "$out" == "khoor" ]] && ok "k=29 == k=3" || bad "k=29: $out"

# --- decrypt round-trip ---
plain="The quick brown fox jumps over the lazy dog."
for k in 1 7 13 25; do
    enc=$(echo "$plain" | ./caesar -e -k $k)
    dec=$(echo "$enc"   | ./caesar -d -k $k)
    [[ "$dec" == "$plain" ]] && ok "roundtrip k=$k" || bad "roundtrip k=$k: '$dec'"
done

# file input
echo "secret message" > /tmp/_caesar_in.$$
out=$(./caesar -e -k 4 /tmp/_caesar_in.$$)
[[ "$out" == "wigvix qiwweki" ]] && ok "read from file" || bad "file: $out"
rm -f /tmp/_caesar_in.$$

# --- error cases ---
check_rc(){ local desc=$1 expected=$2; shift 2; set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e; [[ $rc -eq $expected ]] && ok "$desc rc=$rc" || bad "$desc: expected $expected got $rc"; }

check_rc "no args"           1 ./caesar
check_rc "missing -k value"  1 ./caesar -e -k
check_rc "junk -k"           1 ./caesar -e -k abc
check_rc "unknown flag"      1 ./caesar -e -k 3 --xyz
check_rc "missing -e/-d"     1 ./caesar -k 3
check_rc "no such file"      1 ./caesar -e -k 3 /nonexistent/file

# --- auto-break ---
note "auto-break (chi-squared)"
plain_long="The quick brown fox jumps over the lazy dog. It was the best of times it was the worst of times. We hold these truths to be self evident that all men are created equal."
for k in 3 7 11 17 23; do
    enc=$(echo "$plain_long" | ./caesar -e -k $k)
    out=$(echo "$enc" | ./caesar_break 2>break.log)
    if [[ "$out" == "$plain_long" ]]; then ok "break k=$k -> plaintext"
    else bad "break k=$k: got '$out'"; fi
    grep -q "best key: $k" break.log && ok "break k=$k report key" || bad "break k=$k report: $(cat break.log)"
done

# break: file input
echo "$plain_long" | ./caesar -e -k 5 > /tmp/_cipher.$$
out=$(./caesar_break /tmp/_cipher.$$ 2>/dev/null)
[[ "$out" == "$plain_long" ]] && ok "break: file input" || bad "break file: $out"
rm -f /tmp/_cipher.$$

# break: empty
echo -n "" | ./caesar_break >/dev/null 2>&1 && bad "break should reject empty" || ok "break rejects empty"

# --- sanitizers ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
echo "Hello" | ./caesar.dbg -e -k 3 >/dev/null && ok "ASan run ok" || bad "ASan run"
echo "$plain_long" | ./caesar.dbg -e -k 11 | ./caesar_break.dbg >/dev/null 2>&1 && ok "ASan break ok" || bad "ASan break"

# --- valgrind ---
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
