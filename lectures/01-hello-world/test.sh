#!/usr/bin/env bash
# test.sh — lecture 01 acceptance test.
# Builds every variant, runs them, diffs expected output, runs Valgrind on
# the libc binaries. Exits non-zero on any failure.

set -euo pipefail

cd "$(dirname "$0")"

PASS=0
FAIL=0
note() { printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok()   { printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad()  { printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

# --- clean slate ---
make -s clean

# --- 1. release build ---
note "release build (strict warnings)"
if make -s 2>build.log; then
    if [[ -s build.log ]]; then
        bad "warnings emitted on release build"; cat build.log
    else
        ok "release build clean"
    fi
else
    bad "release build failed"; cat build.log; exit 1
fi

# --- 2. output check: hello ---
note "running ./hello"
out=$(./hello)
if [[ "$out" == "Hello, World!" ]]; then ok "hello output"; else bad "hello output: '$out'"; fi

# --- 3. output check: hello_nostdlib ---
note "running ./hello_nostdlib"
out=$(./hello_nostdlib)
if [[ "$out" == "Hello, World!" ]]; then ok "hello_nostdlib output"; else bad "hello_nostdlib output: '$out'"; fi

# --- 4. output check: challenge (no args) ---
out=$(./challenge)
if [[ "$out" == "Hello, World!" ]]; then ok "challenge default"; else bad "challenge default: '$out'"; fi

# --- 5. output check: challenge Alice ---
out=$(./challenge Alice)
if [[ "$out" == "Hello, Alice!" ]]; then ok "challenge Alice"; else bad "challenge Alice: '$out'"; fi

# --- 6. challenge: rejects too many args ---
if ./challenge a b 2>/dev/null; then bad "challenge accepted too many args"; else ok "challenge rejects too many args"; fi

# --- 7. challenge: rejects control chars (must exit 2) ---
set +e
./challenge "$(printf 'bad\tname')" >/dev/null 2>&1
rc=$?
set -e
if [[ $rc -eq 2 ]]; then ok "challenge rejects tab"; else bad "challenge rc=$rc on bad input"; fi

# --- 8. sanitizer build ---
note "sanitizer build"
if make -s debug 2>build.log; then
    if [[ -s build.log ]]; then
        bad "warnings emitted on sanitizer build"; cat build.log
    else
        ok "sanitizer build clean"
    fi
else
    bad "sanitizer build failed"; cat build.log; exit 1
fi
note "running ASan variants"
./hello.dbg >/dev/null && ok "hello.dbg runs"
./challenge.dbg Bob >/dev/null && ok "challenge.dbg runs"

# --- 9. valgrind ---
if command -v valgrind >/dev/null 2>&1; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind found errors"; cat vg.log; fi
else
    note "valgrind not installed — skipping"
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
