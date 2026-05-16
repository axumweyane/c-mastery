#!/usr/bin/env bash
# test.sh — lecture 08 acceptance test.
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

# --- selftest ---
out=$(./strings --selftest 2>&1)
echo "$out" | grep -q "0 failures" && ok "strings selftest" || { bad "selftest:"; echo "$out"; }

# --- fuzz 50_000 rounds ---
out=$(./strings --fuzz 50000 2>&1)
echo "$out" | grep -q "0 failures" && ok "strings fuzz 50k" || { bad "fuzz:"; echo "$out"; }

# --- utf8 ASCII baseline ---
out=$(./utf8_count --check "hello" 2>&1)
grep -q "bytes:       5"        <<<"$out" && ok "utf8 ASCII bytes"   || bad "ascii bytes: $out"
grep -q "codepoints:  5"        <<<"$out" && ok "utf8 ASCII cp"      || bad "ascii cp: $out"

# --- utf8 multibyte ---
# "café" = c (1) a (1) f (1) é (2 bytes) = 5 bytes, 4 codepoints
out=$(./utf8_count --check 'café')
grep -q "bytes:       5"   <<<"$out" && ok "utf8 café bytes" || bad "café bytes: $out"
grep -q "codepoints:  4"   <<<"$out" && ok "utf8 café cp"    || bad "café cp: $out"

# Japanese "日本語" = 3 codepoints, 9 bytes (each 3-byte)
out=$(./utf8_count --check '日本語')
grep -q "bytes:       9"   <<<"$out" && ok "ja bytes"  || bad "ja bytes: $out"
grep -q "codepoints:  3"   <<<"$out" && ok "ja cp"     || bad "ja cp: $out"

# Emoji: ❤️ = U+2764 (3 bytes) + U+FE0F (3 bytes) variation selector = 2 cp, 6 bytes
out=$(./utf8_count --check '❤️')
grep -q "bytes:       6"   <<<"$out" && ok "emoji bytes" || bad "emoji bytes: $out"
grep -q "codepoints:  2"   <<<"$out" && ok "emoji cp"    || bad "emoji cp: $out"

# Invalid UTF-8 -> rc 3
printf '\xC3\x28' > /tmp/_bad.$$    # 0xC3 lead expecting a continuation, 0x28 is ASCII '(' — not continuation
set +e
./utf8_count /tmp/_bad.$$ >/dev/null 2>&1; rc=$?
set -e
[[ $rc -eq 3 ]] && ok "utf8 rejects invalid (rc=3)" || bad "invalid rc=$rc"
rm -f /tmp/_bad.$$

# Stdin
out=$(echo "abc" | ./utf8_count)
grep -q "codepoints:  4" <<<"$out" && ok "utf8 stdin (4 cp incl newline)" || bad "utf8 stdin: $out"

# Long fuzz vs libc covering strlen/strcmp/strchr/strstr
out=$(./strings --fuzz 200000 2>&1)
echo "$out" | grep -q "0 failures" && ok "strings fuzz 200k" || bad "fuzz 200k: $out"

# --- sanitizers ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./strings.dbg --selftest >/dev/null && ok "ASan strings selftest" || bad "ASan strings"
./strings.dbg --fuzz 5000 >/dev/null && ok "ASan strings fuzz" || bad "ASan fuzz"
./utf8_count.dbg --check 'café 日本' >/dev/null && ok "ASan utf8" || bad "ASan utf8"

# --- valgrind ---
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
