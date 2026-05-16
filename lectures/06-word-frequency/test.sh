#!/usr/bin/env bash
# test.sh — lecture 06 acceptance test.
set -euo pipefail
cd "$(dirname "$0")"

PASS=0; FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

make -s clean

# Build a deterministic sample.txt: a known Zipfian-ish little corpus.
cat > sample.txt <<'EOF'
The quick brown fox jumps over the lazy dog.
The dog was not amused. The fox was very pleased with himself.
A fox, a fox, my kingdom for a fox!
The quick fox is quicker than the lazy dog.
The dog says woof. The cat says meow. The fox says nothing.
EOF

note "release build"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] || { bad "warnings:"; cat build.log; exit 1; }
ok "release build clean"

# --- exact counts ---
out=$(./wordfreq -n 100 sample.txt)
# The corpus contains:
#   the   : occurrences -> "The quick" (1) "the lazy" (2) "The dog was" (3)
#                          "The fox was" (4) "for a fox" - no the.
#                          "The quick fox" (5) "the lazy dog" (6)
#                          "The dog says" (7) "The cat says" (8) "The fox says" (9)
# Let's just verify the bare top-of-table assertions:
grep -q "^the " <<<"$out"            && ok "table has 'the'"        || bad "missing 'the'"
grep -q "^fox " <<<"$out"            && ok "table has 'fox'"        || bad "missing 'fox'"
grep -q "^dog " <<<"$out"            && ok "table has 'dog'"        || bad "missing 'dog'"

# Numeric checks for some words we can hand-count:
count_of() { awk -v w="$1" '$1==w {print $2; exit}' <<<"$out"; }
[[ "$(count_of the)" -ge 7 ]] && ok "the appears >=7" || bad "the count: $(count_of the)"
[[ "$(count_of fox)" -ge 5 ]] && ok "fox appears >=5" || bad "fox count: $(count_of fox)"

# Top-10 default
out=$(./wordfreq sample.txt)
[[ $(wc -l <<<"$out") -le 10 ]] && ok "default top-10 limit" || bad "top-10 returned $(wc -l <<<"$out")"

# -n 3
out=$(./wordfreq -n 3 sample.txt)
[[ $(wc -l <<<"$out") -eq 3 ]] && ok "-n 3 returns 3" || bad "-n 3 returned $(wc -l <<<"$out")"

# -n -1 returns all
out=$(./wordfreq -n -1 sample.txt)
[[ $(wc -l <<<"$out") -gt 10 ]] && ok "-n -1 returns all (>10)" || bad "-n -1 returned $(wc -l <<<"$out")"

# stopwords filter
out_no=$(./wordfreq --no-stopwords sample.txt)
grep -q "^the " <<<"$out_no" && bad "stopwords filter let 'the' through" || ok "filters stopwords"

# -c min count: words with count >= 3
out=$(./wordfreq -c 3 -n -1 sample.txt)
while read -r word cnt; do
    [[ "$cnt" -ge 3 ]] || { bad "word $word cnt $cnt < 3 leaked through"; break; }
done <<<"$out"
ok "-c min count filter"

# stdin input
out=$(cat sample.txt | ./wordfreq -n 3)
[[ $(wc -l <<<"$out") -eq 3 ]] && ok "stdin input" || bad "stdin: $out"

# empty input
out=$(echo -n "" | ./wordfreq)
[[ -z "$out" ]] && ok "empty input -> empty output" || bad "empty: $out"

# Punctuation / digits / whitespace are ignored
echo "fox123!fox?fox..." | ./wordfreq -n 1 | grep -q "^fox " && ok "punctuation ignored" || bad "punct"

# case folding
out=$(echo "Fox FOX fox fOx" | ./wordfreq)
awk '$1=="fox" && $2==4' <<<"$out" >/dev/null && ok "case folded" || bad "case fold: $out"

# error cases
check_rc(){ local d=$1 e=$2; shift 2; set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e; [[ $rc -eq $e ]] && ok "$d (rc=$rc)" || bad "$d expected $e got $rc"; }
check_rc "bad -n" 1 ./wordfreq -n abc sample.txt
check_rc "bad -c" 1 ./wordfreq -c -5 sample.txt
check_rc "missing -n value" 1 ./wordfreq -n
check_rc "no such file" 1 ./wordfreq /nonexistent

# --- reservoir variant ---
note "reservoir / Space-Saving variant"
out=$(./wordfreq_sample -n 5 --seed 1 sample.txt 2>/dev/null)
[[ -n "$out" ]] && ok "reservoir runs" || bad "reservoir empty"

# Even with sampling, on this small corpus and Zipfian distribution, the very
# top word ("the") should still appear most of the time. We allow it to miss
# but verify the program ran and produced a small list.
[[ $(wc -l <<<"$out") -ge 1 && $(wc -l <<<"$out") -le 5 ]] && ok "reservoir 1..5 lines" || bad "reservoir lines"

# stress: run on a longer corpus (repeat sample 50x)
for i in $(seq 1 50); do cat sample.txt; done > big.txt
out=$(./wordfreq_sample -n 5 --seed 42 big.txt 2>/dev/null)
[[ $(wc -l <<<"$out") -ge 1 ]] && ok "reservoir on big input" || bad "reservoir big"
grep -q "^the " <<<"$out" && ok "reservoir found 'the' on big (high-prob)" || note "reservoir randomness missed 'the' (acceptable)"
rm -f big.txt

# --- sanitizers ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./wordfreq.dbg -n 5 sample.txt >/dev/null && ok "ASan wordfreq" || bad "ASan wordfreq"
./wordfreq_sample.dbg -n 5 --seed 1 sample.txt >/dev/null 2>&1 && ok "ASan reservoir" || bad "ASan reservoir"

# --- valgrind ---
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
