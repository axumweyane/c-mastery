#!/usr/bin/env bash
# test.sh — lecture 14 acceptance test.
cd "$(dirname "$0")"

PASS=0; FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

make -s clean
note "release build (static + shared)"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] || { bad "warnings:"; cat build.log; exit 1; }
ok "release build clean"

# artifacts
[[ -f build/libnumtools.a ]]                      && ok "libnumtools.a present"  || bad ".a missing"
[[ -f build/libnumtools.so.1.0.0 ]]               && ok ".so.1.0.0 present"      || bad ".so missing"
[[ -L build/libnumtools.so.1 ]]                   && ok ".so.1 is symlink"       || bad ".so.1 symlink missing"
[[ -L build/libnumtools.so ]]                     && ok ".so is symlink"         || bad ".so symlink missing"

# SONAME embedded?
readelf -d build/libnumtools.so.1.0.0 | grep -q "SONAME.*libnumtools.so.1" && ok "SONAME = libnumtools.so.1" || bad "SONAME wrong"

# Unit tests pass
make -s test | tail -1 | grep -q "PASS" && ok "unit tests pass" || bad "unit tests"

# Example linking against static
make -s example_static && ok "example_static built" || bad "example_static"
out=$(./build/example_static)
echo "$out" | grep -q "Using numtools-1.0.0" && ok "example_static runs" || bad "example_static: $out"

# Example linking against shared
make -s example_shared && ok "example_shared built" || bad "example_shared"
# ldd should show our libnumtools
ldd ./build/example_shared | grep -q "libnumtools.so.1" && ok "example_shared dynlinks libnumtools.so.1" || bad "shared link wrong"
out=$(./build/example_shared)
echo "$out" | grep -q "Using numtools-1.0.0" && ok "example_shared runs" || bad "example_shared: $out"

# Install to /tmp prefix
PREFIX=/tmp/numtools-install.$$
rm -rf "$PREFIX"
make -s install PREFIX="$PREFIX" && ok "make install" || bad "make install"
[[ -f $PREFIX/lib/libnumtools.a ]]   && ok "installed .a"  || bad "installed .a missing"
[[ -L $PREFIX/lib/libnumtools.so.1 ]] && ok "installed soname symlink" || bad "soname symlink"
[[ -f $PREFIX/include/numtools.h ]]   && ok "installed header"        || bad "header"
[[ -f $PREFIX/lib/pkgconfig/numtools.pc ]] && ok "installed pkgconfig" || bad "pkgconfig"

# pkg-config integration
if command -v pkg-config >/dev/null; then
    cf=$(PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" pkg-config --cflags numtools)
    lf=$(PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" pkg-config --libs numtools)
    [[ "$cf" == *"-I$PREFIX/include"* ]] && ok "pkg-config --cflags includes -I prefix" || bad "cflags: $cf"
    [[ "$lf" == *"-L$PREFIX/lib"* && "$lf" == *"-lnumtools"* ]] && ok "pkg-config --libs has -L and -l" || bad "libs: $lf"

    # Build example from installed lib using pkg-config flags
    gcc $cf examples/example.c $lf -Wl,-rpath,"$PREFIX/lib" -o /tmp/_ex.$$
    out=$(/tmp/_ex.$$)
    echo "$out" | grep -q "Using numtools-1.0.0" && ok "build-against-installed runs" || bad "installed: $out"
    rm -f /tmp/_ex.$$
fi

# CMake variant
if command -v cmake >/dev/null; then
    note "CMake variant"
    rm -rf cmake_build
    cmake -S cmake -B cmake_build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release >cmake.log 2>&1
    if [[ $? -eq 0 ]]; then
        cmake --build cmake_build >>cmake.log 2>&1 && ok "cmake build" || { bad "cmake build"; tail cmake.log; }
        ctest --test-dir cmake_build --output-on-failure >>cmake.log 2>&1 && ok "ctest" || { bad "ctest"; tail cmake.log; }
        # CMake builds .a and .so.1.0.0 with same SONAME
        [[ -f cmake_build/libnumtools.a ]] && ok "cmake .a present" || bad "cmake .a"
        [[ -f cmake_build/libnumtools.so.1.0.0 ]] && ok "cmake .so.1.0.0 present" || bad "cmake .so missing"
        readelf -d cmake_build/libnumtools.so.1.0.0 | grep -q "SONAME.*libnumtools.so.1" && ok "cmake SONAME correct" || bad "cmake SONAME"
    else
        bad "cmake configure"; tail cmake.log
    fi
fi

# Sanitizers
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }
./build/test_numtools.dbg | tail -1 | grep -q "PASS" && ok "ASan tests pass" || bad "ASan tests"

# Valgrind
if command -v valgrind >/dev/null; then
    note "valgrind"
    if make -s valgrind >vg.log 2>&1; then ok "valgrind clean"
    else bad "valgrind errors"; tail -50 vg.log; fi
fi

# Cleanup
rm -rf "$PREFIX" cmake_build cmake.log build.log vg.log

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
