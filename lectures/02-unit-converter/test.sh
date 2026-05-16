#!/usr/bin/env bash
# test.sh — lecture 02 acceptance test.

set -euo pipefail
cd "$(dirname "$0")"

PASS=0
FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

# Compare two floats within a tolerance.
near() {  # near val expected eps
    awk -v v="$1" -v e="$2" -v eps="$3" 'BEGIN{ d=v-e; if(d<0)d=-d; exit !(d<eps) }'
}

make -s clean

note "release build"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
if [[ -s build.log ]]; then bad "release build has warnings:"; cat build.log; exit 1; fi
ok "release build clean"

# --- success cases ---
out=$(./convert 100 c f); val=$(awk '{print $4}' <<<"$out")
near "$val" 212.0 0.001 && ok "100 C -> F = 212" || bad "100C->F: $out"

out=$(./convert 0 c k); val=$(awk '{print $4}' <<<"$out")
near "$val" 273.15 0.001 && ok "0 C -> K = 273.15" || bad "0C->K: $out"

out=$(./convert 5 km mi); val=$(awk '{print $4}' <<<"$out")
near "$val" 3.10686 0.001 && ok "5 km -> mi" || bad "5km->mi: $out"

out=$(./convert 1 mi km); val=$(awk '{print $4}' <<<"$out")
near "$val" 1.609344 0.001 && ok "1 mi -> km" || bad "$out"

out=$(./convert 70 kg lb); val=$(awk '{print $4}' <<<"$out")
near "$val" 154.3236 0.01 && ok "70 kg -> lb" || bad "$out"

out=$(./convert 1 lb oz); val=$(awk '{print $4}' <<<"$out")
near "$val" 16.0 0.01 && ok "1 lb -> oz" || bad "$out"

out=$(./convert 12 in ft); val=$(awk '{print $4}' <<<"$out")
near "$val" 1.0 0.0001 && ok "12 in -> ft" || bad "$out"

out=$(./convert -40 c f); val=$(awk '{print $4}' <<<"$out")
near "$val" -40.0 0.001 && ok "-40 C -> F (the famous one)" || bad "$out"

# case-insensitive unit names
out=$(./convert 1 KM mi); val=$(awk '{print $4}' <<<"$out")
near "$val" 0.621371 0.001 && ok "uppercase units" || bad "$out"

# --list / --help
./convert --list | grep -q "length:" && ok "--list shows length" || bad "--list"
./convert --help 2>&1 | grep -q "usage:" && ok "--help works" || bad "--help"

# --- error cases ---
check_rc() {  # check_rc description expected_rc cmd...
    local desc=$1 expected=$2; shift 2
    set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e
    if [[ $rc -eq $expected ]]; then ok "$desc (rc=$rc)"; else bad "$desc: expected rc=$expected got $rc"; fi
}

check_rc "no args -> rc=1"          1 ./convert
check_rc "1 arg, not flag -> rc=1"  1 ./convert 5
check_rc "2 args -> rc=1"           1 ./convert 5 km
check_rc "5 args -> rc=1"           1 ./convert 5 km mi extra
check_rc "bad number -> rc=2"       2 ./convert abc km mi
check_rc "trailing junk -> rc=2"    2 ./convert 3.14xyz km mi
check_rc "unknown from -> rc=2"     2 ./convert 1 furlong mi
check_rc "unknown to -> rc=2"       2 ./convert 1 km xyz
check_rc "dim mismatch -> rc=2"     2 ./convert 100 c kg
check_rc "overflow -> rc=2"         2 ./convert 1e500 km mi
check_rc "empty number -> rc=2"     2 ./convert "" km mi

# --- REPL smoke test ---
out=$(printf '100 c f\n5 km mi\nquit\n' | ./convert_repl)
echo "$out" | grep -q "212.0000" && ok "repl: 100 c f" || bad "repl: $out"
echo "$out" | grep -q "3.1069 mi" && ok "repl: 5 km mi" || bad "repl: $out"

# REPL: _ recall
out=$(printf '5 km mi\n_ ft\nquit\n' | ./convert_repl)
echo "$out" | grep -q "16404" && ok "repl: _ ft" || bad "repl recall: $out"

# REPL EOF / Ctrl-D
echo "" | ./convert_repl >/dev/null && ok "repl handles EOF" || bad "repl EOF"

# --- sanitizer build ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./convert.dbg 100 c f >/dev/null && ok "ASan run ok" || bad "ASan run failed"
printf '5 km mi\nquit\n' | ./convert_repl.dbg >/dev/null && ok "ASan repl ok" || bad "ASan repl failed"

# --- valgrind ---
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -40 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
