#!/usr/bin/env bash
# test.sh — lecture 12 acceptance test.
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

# plugins built
for p in upper reverse word_count bad_abi; do
    [[ -f plugins/$p.so ]] && ok "plugin $p.so built" || bad "$p.so missing"
done

# --list shows good plugins, skips bad_abi
stdout=$(./host --list 2>/dev/null)
stderr=$(./host --list 2>&1 >/dev/null)
echo "$stdout" | grep -q "^  upper"      && ok "list has upper"      || bad "$stdout"
echo "$stdout" | grep -q "^  reverse"    && ok "list has reverse"    || bad "$stdout"
echo "$stdout" | grep -q "^  word_count" && ok "list has word_count" || bad "$stdout"
echo "$stdout" | grep -q "bad_abi"       && bad "bad_abi leaked into stdout list" || ok "bad_abi skipped from list"
echo "$stderr" | grep -q "ABI"           && ok "bad_abi reported on stderr"       || bad "no ABI mention on stderr"

# run upper
out=$(./host run upper hello world)
[[ "$out" == "HELLO WORLD" ]] && ok "upper hello world" || bad "upper: $out"

# run reverse
out=$(./host run reverse hello world)
[[ "$out" == "olleh dlrow" ]] && ok "reverse" || bad "reverse: $out"

# run word_count
out=$(./host run word_count hello world)
echo "$out" | grep -qE 'words=2[[:space:]]+bytes=10' && ok "word_count" || bad "wc: $out"

# unknown plugin
check_rc(){ local d=$1 e=$2; shift 2; set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e; [[ $rc -eq $e ]] && ok "$d rc=$rc" || bad "$d expected $e got $rc"; }

check_rc "unknown plugin"      2 ./host run xyz hello
check_rc "no args"             1 ./host
check_rc "run without name"    1 ./host run
check_rc "bogus flag"          1 ./host --foo

# host_chain pipeline
# alphabetical order: bad_abi (skipped) -> reverse -> upper -> word_count
out=$(./host_chain Hello World 2>/dev/null)
# After reverse: "olleH dlroW", after upper: "OLLEH DLROW", word_count sees 2 tokens
# of 5 bytes each (whitespace is the splitter, not counted) -> bytes=10
echo "$out" | grep -qE 'words=2[[:space:]]+bytes=10' && ok "chain final stage word_count" || bad "chain: $out"

# PLUGIN_DIR env override
mkdir -p /tmp/_emptyplug.$$
PLUGIN_DIR=/tmp/_emptyplug.$$ ./host --list 2>/dev/null | grep -q "upper" && bad "empty PLUGIN_DIR shouldn't list upper" || ok "PLUGIN_DIR override works"
rmdir /tmp/_emptyplug.$$

# sanitizers (host only, not plugins)
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./host.dbg --list >/dev/null 2>&1 && ok "ASan host --list" || bad "ASan list"
./host.dbg run upper hello >/dev/null 2>&1 && ok "ASan host run" || bad "ASan run"
./host_chain.dbg hello world >/dev/null 2>&1 && ok "ASan host_chain" || bad "ASan chain"

# valgrind
if command -v valgrind >/dev/null; then
    note "valgrind"
    # dlopen creates "still reachable" allocations -- we filter for definite leaks only
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

rm -f build.log vg.log

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
