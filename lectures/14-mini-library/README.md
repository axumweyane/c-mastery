# Lecture 14 — Mini Library (libnumtools as `.a` and `.so`)

## Goal

Take a small C codebase and package it as a **proper library**:

1. A clean public header (`include/numtools.h`) with versioned ABI.
2. A static library (`libnumtools.a`) for embedding.
3. A shared library (`libnumtools.so.1.0.0` with a SONAME of
   `libnumtools.so.1`) for runtime linking.
4. **pkg-config** file so consumers can use `pkg-config --cflags --libs numtools`.
5. **`make install`** that installs all of the above into `$PREFIX`.
6. Examples that link against both flavours.
7. **CMake variant** that produces equivalent artifacts.

## Recommended viewing

- **Jacob Sorber — "Static and shared libraries in C"**
  <https://www.youtube.com/watch?v=t5jxBkO_X8E>
- **The classic write-up: David A. Wheeler's "Program Library HOWTO"**
  <https://tldp.org/HOWTO/Program-Library-HOWTO/>
- **CMake docs — `add_library()` and `target_link_libraries`**

## What libnumtools contains

Simple numerical utilities:

| Function                                    | Use                            |
|---------------------------------------------|--------------------------------|
| `nt_gcd(int, int)`                          | Greatest common divisor        |
| `nt_lcm(int, int)`                          | Least common multiple          |
| `nt_isprime(unsigned long)`                 | Miller-Rabin primality test    |
| `nt_factorial(int)` -> `unsigned long long` | n! with overflow check         |
| `nt_pow_mod(uint64_t, uint64_t, uint64_t)`  | modular exponentiation         |
| `nt_version_string(void)`                   | "numtools-1.0.0"               |

## Layout

```
include/numtools.h          public header
src/numtools.c              implementation
tests/test_numtools.c       unit tests (link against the lib)
examples/example.c          a tiny consumer
cmake/CMakeLists.txt        equivalent CMake build
numtools.pc.in              pkg-config template
Makefile                    the GNU make build (this is the main story)
test.sh                     orchestrates: build, test, install --prefix=...
                            then verify both example + pkg-config work
notes.md                    SONAME, versioning, why two librares
```

## Build / install / test

```bash
make
make test
make install PREFIX=/tmp/install   # tests assume this path
./test.sh                          # full pipeline including CMake variant
```

## Library versioning

We use the classic 3-number scheme:

- `libnumtools.so` -> symlink to `libnumtools.so.1` (compile-time)
- `libnumtools.so.1` -> symlink to `libnumtools.so.1.0.0` (runtime, SONAME)
- `libnumtools.so.1.0.0` -> the real file

A consumer linked with `-lnumtools` records the **SONAME** (`libnumtools.so.1`)
in its ELF — not the full filename. That way you can ship a bugfix
`libnumtools.so.1.0.1` and existing binaries pick it up automatically,
but bumping to ABI-incompatible `libnumtools.so.2` doesn't break them.
