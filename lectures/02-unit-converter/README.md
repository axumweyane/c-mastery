# Lecture 02 — Unit Converter (with proper input validation)

## Goal

By the end you should be comfortable with:

1. Parsing **floating-point** input from the command line with `strtod`.
   (Spoiler: `atof` is bad. `scanf("%lf", ...)` is also bad. `strtod` is the answer.)
2. Detecting **every** way `strtod` can tell you "this isn't a number":
   - no digits consumed (`endptr == s`)
   - trailing junk (`*endptr != '\0'` and not whitespace)
   - overflow (`errno == ERANGE` and result is `HUGE_VAL`)
   - underflow (`errno == ERANGE` and result is tiny)
3. Using `argv` safely — never assume `argv[1]` exists.
4. Returning the **right exit code** (UNIX convention: 0 = success, 1 = usage, 2 = bad input).
5. Writing a CLI you'd actually be OK shipping.

## Recommended viewing

- **Jacob Sorber — "How to handle command-line arguments in C"**
  <https://www.youtube.com/watch?v=aP1ijjeZc24>
- **Jacob Sorber — "Don't use atoi/atof in your C programs"**
  <https://www.youtube.com/watch?v=2pNiVQ-x4Cs>
- **CS50 — Week 2 (arrays / argv)**.

## What this program does

```
$ ./convert 100 c f
100.0000 °C = 212.0000 °F

$ ./convert 5 km mi
5.0000 km = 3.1069 mi

$ ./convert 70 kg lb
70.0000 kg = 154.3236 lb

$ ./convert --list
length:  m, km, cm, mm, in, ft, mi, yd
weight:  g, kg, mg, lb, oz
temp:    c, f, k

$ ./convert 100 c kg
error: cannot convert temperature to weight
$ echo $?
2
```

## Why `strtod` and not the alternatives?

| Function          | Failure mode                                    |
|-------------------|-------------------------------------------------|
| `atof("abc")`     | Returns 0.0 silently. You'll never know.        |
| `scanf("%lf", x)` | Tells you "1 conversion succeeded", but doesn't tell you about trailing junk. `"3.14xyz"` matches happily. |
| `strtod`          | Reports start/end of parsed region via `endptr`, sets `errno` on overflow, and never lies. |

This lecture is your "never use `atoi`/`atof` again" inoculation.

## What's here

| File           | Role |
|----------------|------|
| `convert.c`    | Main program. Reads `<value> <from> <to>`, prints converted result. |
| `challenge.c`  | Interactive REPL variant. Reads lines from stdin, supports history-free recall of last result via `_`. |
| `Makefile`     | Strict warnings, ASan, valgrind, asm |
| `test.sh`      | ~25 acceptance checks: success cases, error cases, edge cases |
| `notes.md`     | Assembly observations |

## Build / test

```bash
make
./test.sh
```
