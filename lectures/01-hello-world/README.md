# Lecture 01 — Hello, World (and what `printf` actually does)

## Goal

By the end of this lecture you should be able to answer:

1. What does the C compiler actually do when you type `gcc hello.c`?
2. What are the four stages (preprocess → compile → assemble → link)?
3. What's inside `stdio.h` that makes `printf` work?
4. What happens if we drop `stdio.h` and the C runtime entirely?
5. How do we read the generated assembly?

## Recommended viewing

- **CS50 2024 — Week 1 (C basics).** Watch the first ~25 minutes (the `hello.c`
  walkthrough up to "what's `#include`").
  <https://cs50.harvard.edu/x/2024/weeks/1/>
- **Jacob Sorber — "How are C programs compiled?"**
  <https://www.youtube.com/watch?v=N2y6csonII4>

## What's in this folder

| File                | Purpose                                                          |
|---------------------|------------------------------------------------------------------|
| `hello.c`           | Idiomatic K&R-style hello world with heavy commentary            |
| `hello_nostdlib.c`  | Same output, but **no libc** — direct `write(2)` syscall via inline asm. Shows what `printf` hides. |
| `challenge.c`       | Reads argv, prints a personalised banner, validates input safely |
| `Makefile`          | Standard 4 targets (`make`, `debug`, `valgrind`, `asm`)          |
| `test.sh`           | Builds every variant, runs them, diffs expected output, runs Valgrind |
| `notes.md`          | Observations after reading the generated `.s` files              |

## The four stages — demo

```bash
# 1. preprocess: handle #include / #define, produce a single .i file
gcc -E hello.c -o hello.i

# 2. compile: .i → assembly (.s), -masm=intel to get Intel-syntax (easier to read)
gcc -S -masm=intel hello.i -o hello.s

# 3. assemble: .s → object file (.o), machine code with unresolved symbols
gcc -c hello.s -o hello.o

# 4. link: .o + libc startup files → executable
gcc hello.o -o hello
```

`make stages` will run all four for you.

## How to run

```bash
make           # release build (strict warnings, no sanitizers)
make debug     # ASan + UBSan build
make valgrind  # runs valgrind on the release binary
make asm       # produces hello.s in Intel syntax
./test.sh      # full verification
```

## Why "no warnings" matters

We compile with:
```
-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wnull-dereference -Wstrict-prototypes
```

A C program that compiles cleanly under these flags has already dodged 60-70%
of the bugs that bite junior C programmers. Treat warnings as errors.
