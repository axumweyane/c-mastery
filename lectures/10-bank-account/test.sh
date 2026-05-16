#!/usr/bin/env bash
# test.sh — lecture 10 acceptance test.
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

export BANK_LOG=$PWD/test-bank.log
rm -f "$BANK_LOG"

# scenario
./bank create   alice 1000     && ok "create alice"   || bad "create alice"
./bank create   bob   500      && ok "create bob"     || bad "create bob"
./bank deposit  alice 250      && ok "deposit alice"  || bad "deposit"
./bank withdraw bob   100      && ok "withdraw bob"   || bad "withdraw"
./bank transfer alice bob 300  && ok "transfer"       || bad "transfer"

# balances: alice = 1000 + 250 - 300 = 950 ; bob = 500 - 100 + 300 = 700
out=$(./bank balance alice); [[ "$out" == "alice: 950.00" ]] && ok "alice balance" || bad "alice: $out"
out=$(./bank balance bob);   [[ "$out" == "bob: 700.00"   ]] && ok "bob balance"   || bad "bob: $out"

# log has 5 entries
[[ $(wc -l < "$BANK_LOG") -eq 5 ]] && ok "log has 5 lines" || bad "log lines: $(wc -l < $BANK_LOG)"

# verify integrity
./bank verify | grep -q "OK (5 events)" && ok "verify clean" || bad "verify"
./bank_verify "$BANK_LOG" | grep -q "OK (5 events)" && ok "standalone verify clean" || bad "standalone verify"

# error cases
check_rc(){ local d=$1 e=$2; shift 2; set +e; "$@" >/dev/null 2>&1; local rc=$?; set -e; [[ $rc -eq $e ]] && ok "$d rc=$rc" || bad "$d expected $e got $rc"; }

check_rc "create duplicate"      2 ./bank create alice 100
check_rc "bad amount (letters)"  2 ./bank deposit alice abc
check_rc "negative amount"       2 ./bank deposit alice -10
check_rc "unknown account"       2 ./bank balance nobody
check_rc "withdraw too much"     2 ./bank withdraw bob 99999
check_rc "transfer too much"     2 ./bank transfer bob alice 99999
check_rc "transfer to unknown"   2 ./bank transfer alice nobody 10
check_rc "no args"               1 ./bank
check_rc "unknown subcommand"    1 ./bank foo

# tamper detection: alter a number in the middle of the log
note "tamper detection"
cp "$BANK_LOG" "$BANK_LOG.bak"
# Tamper with the cents field in the 3rd line (deposit alice 250).
python3 - "$BANK_LOG" <<'PY'
import sys
path = sys.argv[1]
lines = open(path).readlines()
parts = lines[2].split('|')
parts[4] = '9999'
lines[2] = '|'.join(parts)
open(path, 'w').writelines(lines)
PY

set +e; ./bank verify > vlog 2>&1; rc=$?; set -e
[[ $rc -eq 4 ]] && grep -q "BROKEN" vlog && ok "tamper detected (rc=4)" || { bad "tamper: rc=$rc"; cat vlog; }

set +e; ./bank_verify "$BANK_LOG" > vlog 2>&1; rc=$?; set -e
[[ $rc -eq 4 ]] && grep -q "BROKEN" vlog && ok "standalone tamper detected" || { bad "standalone tamper rc=$rc"; cat vlog; }

# Restore + reverify
cp "$BANK_LOG.bak" "$BANK_LOG"
./bank verify | grep -q "OK" && ok "verify after restore" || bad "restore verify"
rm -f "$BANK_LOG.bak" vlog

# empty log (file exists but no entries): verify reports 0 events
: > "$BANK_LOG"
./bank_verify "$BANK_LOG" | grep -q "0 events" && ok "verify empty log" || bad "verify empty"

# missing log file -> standalone verify errors out
rm -f "$BANK_LOG"
set +e; ./bank_verify "$BANK_LOG" >/dev/null 2>&1; rc=$?; set -e
[[ $rc -ne 0 ]] && ok "missing log -> nonzero rc=$rc" || bad "missing log rc=$rc"

# --- sanitizers ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
rm -f "$BANK_LOG"
./bank.dbg create alice 100 >/dev/null
./bank.dbg deposit alice 25 >/dev/null
./bank.dbg balance alice    >/dev/null && ok "ASan bank" || bad "ASan bank"
./bank_verify.dbg "$BANK_LOG" >/dev/null && ok "ASan bank_verify" || bad "ASan verify"

# --- valgrind ---
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

rm -f "$BANK_LOG" vg.log build.log

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
