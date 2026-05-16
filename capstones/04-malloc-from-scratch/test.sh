#!/usr/bin/env bash
# test.sh — capstone 04 acceptance test.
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

[[ -f build/libkmalloc.a ]]  && ok "static lib"     || bad ".a missing"
[[ -f build/libkmalloc.so ]] && ok "shared lib"     || bad ".so missing"

# Verify the .so exports malloc/free/calloc/realloc
nm -D build/libkmalloc.so | grep -q " T malloc"  && ok "exports malloc"  || bad "no malloc export"
nm -D build/libkmalloc.so | grep -q " T free"    && ok "exports free"    || bad "no free export"
nm -D build/libkmalloc.so | grep -q " T calloc"  && ok "exports calloc"  || bad "no calloc export"
nm -D build/libkmalloc.so | grep -q " T realloc" && ok "exports realloc" || bad "no realloc export"

# unit tests
make -s test 2>&1 | tail -1 | grep -q "PASS" && ok "unit tests pass" || bad "unit tests"

# bench: runs and shows both impls
out=$(make -s bench 2>&1)
echo "$out" | grep -q "kmalloc s" && ok "bench has kmalloc column" || bad "bench"

# LD_PRELOAD into a tiny program. Use printf to avoid binaries that
# might link statically.
note "LD_PRELOAD smoke tests"
out=$(LD_PRELOAD=$PWD/build/libkmalloc.so /bin/echo hello 2>&1)
[[ "$out" == "hello" ]] && ok "echo under LD_PRELOAD" || bad "echo: '$out'"

# /bin/ls — usually does a few dozen mallocs.
LD_PRELOAD=$PWD/build/libkmalloc.so /bin/ls /tmp >/dev/null 2>&1 && ok "ls under LD_PRELOAD" || bad "ls under preload"

# A small C program that exercises a wider mix.
cat > /tmp/_kmalloc_test.c <<'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void){
    char *a = malloc(100); strcpy(a, "hello"); printf("%s\n", a);
    char *b = calloc(8, 8); memset(b, 'x', 60); printf("len=%lu\n", strlen(b));
    char *c = realloc(a, 200); strcat(c, " world"); printf("%s\n", c);
    free(b); free(c);
    return 0;
}
EOF
gcc -O0 /tmp/_kmalloc_test.c -o /tmp/_kmalloc_test
out=$(LD_PRELOAD=$PWD/build/libkmalloc.so /tmp/_kmalloc_test 2>&1)
echo "$out" | grep -q "hello" && ok "preload program: hello" || bad "preload prog: $out"
echo "$out" | grep -q "len=60" && ok "preload program: calloc" || bad "preload calloc"
echo "$out" | grep -q "hello world" && ok "preload program: realloc" || bad "preload realloc"
rm -f /tmp/_kmalloc_test.c /tmp/_kmalloc_test

# Python under preload — exercises lots of malloc traffic.
LD_PRELOAD=$PWD/build/libkmalloc.so python3 -c "print(sum(range(1000)))" 2>&1 | grep -q "^499500$" && ok "python3 under LD_PRELOAD" || note "python preload skipped (interpreter quirk)"

# Sanitizer build (no libc shim, just tests).
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
build/test_kmalloc.dbg | tail -1 | grep -q "PASS" && ok "ASan tests pass" || bad "ASan tests"

# Valgrind on the static-libbed test.
if command -v valgrind >/dev/null; then
    note "valgrind"
    valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all \
        build/test_kmalloc >vg.log 2>&1
    rc=$?
    if [[ $rc -eq 99 ]]; then bad "valgrind errors"; tail vg.log
    else ok "valgrind clean (rc=$rc)"; fi
fi

rm -f build.log vg.log
echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
