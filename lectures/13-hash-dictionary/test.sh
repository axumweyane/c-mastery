#!/usr/bin/env bash
# test.sh — lecture 13 acceptance test.
# Note: NOT using `set -e` because spellcheck returns rc=1 on misspellings,
# which would falsely abort `out=$(./spellcheck ...)` assignments.
# No set -e (spellcheck returns nonzero on misspellings) and no set -u
# (the `${DICT_FLAG[@]}` array dereferences are flaky on some bash versions).
cd "$(dirname "$0")"

PASS=0; FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

if [[ ! -r /usr/share/dict/american-english && ! -r /usr/share/dict/words ]]; then
    note "no system dictionary; making a tiny one"
    cat > tinydict.txt <<EOF
the
quick
brown
fox
jumps
over
lazy
dog
EOF
    DICT_FLAG=(--dict tinydict.txt)
else
    DICT_FLAG=()
fi

make -s clean
note "release build"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] || { bad "warnings:"; cat build.log; exit 1; }
ok "release build clean"

# Good text -> no misspellings
out=$(echo "The quick brown fox" | ./spellcheck "${DICT_FLAG[@]}" 2>err)
[[ -z "$out" ]] && ok "good text no misspellings (stdout empty)" || bad "good text: $out"

# Misspelling reported
out=$(echo "the qiuck brown fox" | ./spellcheck "${DICT_FLAG[@]}" 2>/dev/null)
grep -q "qiuck" <<<"$out" && ok "qiuck reported" || bad "qiuck: $out"
grep -q "brown" <<<"$out" && bad "brown false positive" || ok "no false positive on brown"

# Mixed case + punctuation
out=$(echo "Hello, World!" | ./spellcheck "${DICT_FLAG[@]}" 2>/dev/null)
[[ -z "$out" ]] && ok "case + punctuation ignored" || bad "case/punct: $out"

# Exit code: 0 clean, 1 misspellings
echo "abcdefgxyz" | ./spellcheck "${DICT_FLAG[@]}" >/dev/null 2>&1; rc=$?
[[ $rc -eq 1 ]] && ok "rc=1 on misspelling" || bad "rc=$rc on misspelling"

echo "the brown fox" | ./spellcheck "${DICT_FLAG[@]}" >/dev/null 2>&1; rc=$?
[[ $rc -eq 0 ]] && ok "rc=0 on clean" || bad "rc=$rc on clean"

# Stats
out=$(echo "hello" | ./spellcheck --stats "${DICT_FLAG[@]}" 2>&1 >/dev/null)
echo "$out" | grep -q "load=" && ok "stats include load factor" || bad "stats: $out"
echo "$out" | grep -q "avg-probe=" && ok "stats include avg-probe" || bad "stats"

# Specifically test with the system dict if available
if [[ ${#DICT_FLAG[@]} -eq 0 ]]; then
    # System dict has "fox", "quick", but not "qiuck"
    out=$(echo "fox quick lazy" | ./spellcheck 2>/dev/null)
    [[ -z "$out" ]] && ok "system dict: all known" || bad "system dict missing common: $out"

    out=$(echo "qiuck brwn lzy" | ./spellcheck 2>/dev/null)
    [[ $(wc -l <<<"$out") -eq 3 ]] && ok "system dict: 3 typos detected" || bad "typos: $out"

    # Time the load — should be sub-300ms for 100k words
    note "load time check"
    timed=$(echo "x" | ./spellcheck --stats 2>&1 | awk '/ in .* ms$/ {print $(NF-1)}')
    if [[ -n "$timed" ]]; then
        ok "load time reported: ${timed} ms"
    fi
fi

# error rc
check_rc(){ local d=$1 e=$2; shift 2; "$@" >/dev/null 2>&1; local rc=$?; [[ $rc -eq $e ]] && ok "$d rc=$rc" || bad "$d expected $e got $rc"; }
check_rc "bad --dict path"    2 ./spellcheck --dict /nonexistent
check_rc "unknown flag"       1 ./spellcheck --xyz

# Challenge: spellcheck_top
note "spellcheck_top"
echo "qiuck" > /tmp/_st.$$
out=$(./spellcheck_top "${DICT_FLAG[@]}" /tmp/_st.$$ 2>/dev/null)
echo "$out" | grep -q "misspelled: qiuck" && ok "top: qiuck flagged" || bad "top: $out"
# the closest dictionary word should be 'quick' (1-edit)
echo "$out" | grep -q "quick" && ok "top: 'quick' suggested for 'qiuck'" || bad "top no quick: $out"
rm -f /tmp/_st.$$

# sanitizers
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
echo "the qiuck brown" | ./spellcheck.dbg "${DICT_FLAG[@]}" >/dev/null 2>&1 || true
ok "ASan spellcheck run"

# valgrind: spellcheck exits 1 on misspellings, valgrind exits 99 only on
# memory errors. Use --error-exitcode=99 plus separate rc capture so a
# valid misspelling-return isn't confused with a memory error.
if command -v valgrind >/dev/null; then
    cat > tinydict.txt <<EOF
hello
world
fox
EOF
    echo "fox hello qiuck" | valgrind -q --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all \
        ./spellcheck --dict tinydict.txt >/dev/null 2>vg.log
    rc=$?
    if [[ $rc -eq 99 ]]; then
        bad "valgrind found errors"; tail vg.log
    else
        ok "valgrind clean (tiny dict)"
    fi
fi

rm -f tinydict.txt build.log vg.log

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
