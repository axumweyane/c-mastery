#!/usr/bin/env bash
# test.sh — lecture 03 acceptance test.

set -euo pipefail
cd "$(dirname "$0")"

PASS=0; FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

# near 'actual' 'expected' eps
near(){ awk -v v="$1" -v e="$2" -v eps="$3" 'BEGIN{d=v-e; if(d<0)d=-d; exit !(d<eps)}'; }

# expect EXPR EXPECTED EPS DESC
expect() {
    local expr=$1 expected=$2 eps=$3 desc=$4
    local got
    got=$(./calc "$expr" 2>/dev/null) || { bad "$desc — calc errored"; return; }
    if near "$got" "$expected" "$eps"; then ok "$desc -> $got"
    else bad "$desc: expected $expected got $got"; fi
}

# expect_err EXPR DESC
expect_err() {
    local expr=$1 desc=$2
    set +e; ./calc "$expr" >/dev/null 2>&1; local rc=$?; set -e
    if [[ $rc -eq 2 ]]; then ok "$desc (rc=2)"
    else bad "$desc: expected rc=2 got rc=$rc"; fi
}

make -s clean
note "release build"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] || { bad "warnings:"; cat build.log; exit 1; }
ok "release build clean"

# --- arithmetic ---
expect "1+2"              3        1e-9 "1+2"
expect "1+2*3"            7        1e-9 "precedence *"
expect "(1+2)*3"          9        1e-9 "parens"
expect "10-3-2"           5        1e-9 "left assoc -"
expect "2^3^2"            512      1e-9 "right assoc ^"
expect "10/4"             2.5      1e-9 "/ gives double"
expect "10%3"             1        1e-9 "% works"
expect "-5"               -5       1e-9 "unary minus"
expect "-2^2"             4        1e-9 "-2^2 = (-2)^2 = 4 (calc convention)"
expect "2^-3"             0.125    1e-9 "2^-3 = 0.125 (unary tighter than ^)"
expect "+5"               5        1e-9 "unary plus"
expect "3+4*2/(1-5)^2^3"  3.0001220703125 1e-9 "wiki-classic"
expect "100"              100      1e-9 "single number"
expect ".5"               0.5      1e-9 "leading dot"
expect "1e3"              1000     1e-9 "scientific notation"

# --- whitespace ---
expect "  1  +  2  "      3        1e-9 "extra whitespace"

# --- multiple args joined ---
got=$(./calc 1 + 2)
near "$got" 3 1e-9 && ok "multi-arg join" || bad "multi-arg join: $got"

# --- functions ---
expect "sin(0)"           0        1e-9 "sin 0"
expect "sin(pi/2)"        1        1e-9 "sin pi/2"
expect "cos(0)"           1        1e-9 "cos 0"
expect "sqrt(16)"         4        1e-9 "sqrt 16"
expect "ln(e)"            1        1e-9 "ln e"
expect "log(1000)"        3        1e-9 "log10 1000"
expect "exp(0)"           1        1e-9 "exp 0"
expect "abs(-7)"          7        1e-9 "abs -7"

# --- constants ---
expect "pi"               3.14159265358979 1e-9 "pi"
expect "e"                2.71828182845905 1e-9 "e"

# --- nested ---
expect "sqrt(16) + sin(0) + abs(-3)" 7 1e-9 "nested funcs"

# --- error cases (rc=2) ---
expect_err ""                 "empty expression"
expect_err "1 +"              "trailing operator"
expect_err "(1+2"             "unclosed paren"
expect_err "1+2)"             "extra ')'"
expect_err "foo(1)"           "unknown function"
expect_err "1 @ 2"            "unknown char"
expect_err "1e500"            "overflow"

# IEEE: 1/0 gives inf (warning, but rc=0)
out=$(./calc "1/0" 2>&1)
echo "$out" | grep -qi "inf"      && ok "1/0 -> inf (warning)"     || bad "1/0: $out"
out=$(./calc "sqrt(-1)" 2>&1)
echo "$out" | grep -qi "nan"      && ok "sqrt(-1) -> nan (warning)" || bad "sqrt(-1): $out"

# --- REPL ---
out=$(printf '1+2\n3*4\nquit\n' | ./calc)
echo "$out" | grep -q "^3$"  && ok "repl 1+2" || bad "repl 1+2: $out"
echo "$out" | grep -q "^12$" && ok "repl 3*4" || bad "repl 3*4: $out"

# --- variables (challenge) ---
out=$(printf 'x = 10\nx*x\nsqrt(x*x) + x\nquit\n' | ./calc_vars 2>/dev/null)
echo "$out" | grep -q "^100$" && ok "vars: x*x"     || bad "vars: $out"
echo "$out" | grep -q "^20$"  && ok "vars: combined" || bad "vars combo: $out"

out=$(printf 'undefined_var + 1\nquit\n' | ./calc_vars 2>&1)
echo "$out" | grep -qi "undefined" && ok "vars: error on undefined" || bad "vars undef: $out"

# --- sanitizer build ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./calc.dbg "1+2*3" >/dev/null && ok "ASan run ok" || bad "ASan run failed"
printf 'x=5\nx+1\nquit\n' | ./calc_vars.dbg >/dev/null && ok "ASan vars ok" || bad "ASan vars fail"

# --- valgrind ---
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
