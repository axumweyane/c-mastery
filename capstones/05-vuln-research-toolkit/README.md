# Capstone 05 — `vrtk`: Vulnerability Research Toolkit

## Scope and intent

This is a small **defensive / educational** toolkit you'd use to find
bugs in **your own** software (or authorized targets in a CTF / pentest
engagement). The same workflow Project Zero, the Chrome security team,
and academic groups use:

1. Generate mutated inputs from a corpus.
2. Run the target with each input, watching for crashes.
3. Triage crashes by signal + faulting instruction → vuln class.
4. Iterate.

We ship two intentionally-buggy "victim" programs to fuzz so you can
see the toolkit work end-to-end without ever touching software you
don't own.

## What this is NOT

Not for:
- targeting binaries you don't have permission to test
- bypassing security controls on systems that aren't yours
- generating actual exploits

The toolkit shows you bugs exist. Fixing the bug is the rest of the job
and is the actual security work.

## Components

```
src/fuzzer.c    AFL-style mutation fuzzer: feeds inputs to a target,
                detects timeouts and crashes, saves crashing inputs.
                Mutations: byte flips, arithmetic, splice, insert.
src/tracer.c    ptrace(2)-based syscall tracer. Like a minimal strace.
                Useful when triaging a crash to see what the program
                was doing.
src/classify.c  Reads a saved crash input + the victim, replays it
                under ptrace, captures registers + the faulting
                instruction, and reports a likely vuln class:
                  - NULL deref (segfault at low addresses)
                  - stack overflow (segfault near %rsp)
                  - heap buffer overflow (segfault past mapped heap)
                  - assertion / abort
                  - unhandled signal otherwise
victims/
  victim_easy.c       has a stack buffer overflow on long input
  victim_medium.c     has a NULL-deref on specific magic byte
corpora/
  seeds/              a few starter inputs
tests/
  test_fuzzer.sh      sanity check: fuzzer finds the victim_easy crash
```

## Recommended viewing

- **Michael Hicks — "Coverage-guided fuzzing"** (PL+SE course videos)
- **The original AFL paper / blog posts by lcamtuf**
- **`man ptrace`** — short, well-written

## Quick start

```bash
make
# 1. Build the victims
./victim_easy < corpora/seeds/easy.txt        # should print "ok"

# 2. Fuzz it (5 second run)
./fuzzer -t 5 -o crashes/ -- ./victim_easy

# 3. Trace one of the crashes
./classify crashes/crash-0001.bin -- ./victim_easy
# > signal=SIGSEGV  fault_at=0x...  category=stack-overflow

./test.sh   # full end-to-end
```

## Build / test

```bash
make
./test.sh
```
