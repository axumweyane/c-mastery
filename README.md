# C Programming — Lectures + Capstones

A from-the-ground-up C curriculum aligned with **CS50** and **Jacob Sorber**.
15 lectures, 5 capstones, every program **sanitizer-clean and Valgrind-clean**.

## Toolchain

- Ubuntu 24.04, GCC 13+, Clang 18+, GDB, Valgrind 3.22+
- AddressSanitizer + UndefinedBehaviorSanitizer

## Strict compile flags (every project)

```
-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
-Wnull-dereference -Wstrict-prototypes -g -O2 -fsanitize=address,undefined
```

## Standard Makefile targets

| Target          | What it does                                    |
|-----------------|-------------------------------------------------|
| `make`          | Release build with strict warnings (no sanitizers, -O2) |
| `make debug`    | Debug build with ASan + UBSan (-O1 -g)          |
| `make valgrind` | Runs `valgrind --leak-check=full` on the binary |
| `make asm`      | Emits `*.s` Intel-syntax assembly               |
| `make clean`    | Removes build artifacts                         |
| `./test.sh`     | Compiles, runs, checks output, runs Valgrind    |

## Layout

```
lectures/
  01-hello-world/
  02-unit-converter/
  ...
capstones/
  01-kirsh/
  02-hash-table-lib/
  ...
```

## Watch list

Each lecture's `README.md` links the recommended CS50 / Jacob Sorber video.
