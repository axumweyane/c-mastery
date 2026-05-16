# Lecture 10 — Bank Account (tagged unions + hash-chained audit log)

## Goal

Two ideas, one concrete program:

1. **Tagged unions (a.k.a. sum types)** — model "a value that's one of N
   shapes" without writing a class hierarchy. C's `union` + an enum
   discriminator is the recipe.

2. **Hash-chained audit log** — every event includes the hash of the
   previous event. Tampering with any past entry invalidates every
   subsequent hash. This is how blockchains and Git both work.

The program is a toy bank-account CLI:

```
$ ./bank create alice 1000
$ ./bank create bob 500
$ ./bank deposit alice 250
$ ./bank withdraw bob 100
$ ./bank transfer alice bob 300
$ ./bank balance alice
alice: 950.00
$ ./bank log
2026-05-16 14:32:01  CREATE  alice  +1000.00  hash=0d1f2a...
2026-05-16 14:32:02  CREATE  bob    +500.00   hash=3b4c5d... prev=0d1f2a...
...
$ ./bank verify
audit-log integrity: OK (6 events)
$ # ... someone tampers with the log file ...
$ ./bank verify
audit-log integrity: BROKEN at event #3 (expected hash 8f9a... got 1234...)
```

## Recommended viewing

- **Jacob Sorber — "Tagged unions in C"** <https://www.youtube.com/watch?v=I3oXm9pY8jY>
- **Computerphile — "How blockchains work"** <https://www.youtube.com/watch?v=SSo_EIwHSd4>
- **CS50 — Week 7 (file I/O, persistence)**.

## Files

| File          | Role                                                          |
|---------------|---------------------------------------------------------------|
| `bank.c`      | CLI + persistent ledger; tagged-union events                  |
| `challenge.c` | `bank_verify` — standalone log verifier with **FNV-1a hash chain** |
| `Makefile`    | strict warnings, ASan, valgrind, asm                          |
| `test.sh`     | end-to-end scenarios + tampering detection                    |
| `notes.md`    | unions + tag discipline + why hash-chains work                |

## Storage format

A single append-only file `bank.log`. One event per line, fields
separated by `|`:

```
TS|TYPE|ACCT|ARG1|ARG2|PREV_HASH|HASH
```

ASCII so you can `cat`, `grep`, and tamper with it. The verifier walks
the file end-to-end, recomputing each hash, and reports the first
mismatch.

## Build / test

```bash
make
./test.sh
```
