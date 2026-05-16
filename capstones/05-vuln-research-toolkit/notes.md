# Capstone 05 — Notes

## What we built

A three-piece toolkit you'd use to find bugs in your own software:

| Tool      | Job                                                        |
|-----------|------------------------------------------------------------|
| `fuzzer`  | Mutate seed inputs and feed them to a target; save crashing inputs |
| `tracer`  | Print the syscall trace of one invocation (poor man's strace) |
| `classify`| Replay a crashing input under ptrace and report (signal, faulting address, vuln class) |

Plus two intentionally-buggy victims (`victim_easy`, `victim_medium`)
so you can prove the toolkit works end-to-end without touching anyone
else's software.

## What this is NOT for

Targeting systems you don't have permission to test, generating
exploits, or circumventing protections. The toolkit shows you where
bugs are — fixing them is the actual work.

## The apport gotcha (Ubuntu / systemd-coredump)

Default Ubuntu sets:
```
$ cat /proc/sys/kernel/core_pattern
|/usr/share/apport/apport -p%p -s%s ...
```

When a process gets a fatal signal, the kernel forks the helper from
`core_pattern` (apport) and waits for it before reaping the process.
This **adds ~1 second per crash**. The fuzzer's polling sees the child
"still alive" during that second and trips its timeout — every crash
gets reported as a hang.

Workarounds in increasing order of badness:

1. **Bump the per-exec timeout above 1 second** (our default is 2 s).
   Slow but works without root.
2. **Disable apport globally**: `echo core | sudo tee /proc/sys/kernel/core_pattern`.
   Fast, requires root, persists until reboot.
3. **Set `PR_SET_DUMPABLE=0` in the child before exec.** Standalone
   this works. After execve into a non-suid binary it *should* survive
   per the man page, but in practice apport still fires. Filed as the
   AFL repo's `core_pattern` warning — same root cause.
4. **Trace the target with ptrace** (real AFL does this) — the
   ptracer gets the signal before the kernel hands off to apport.
   ~50 LOC change to our fuzzer.

We pick (1) and document the trade-off.

## What "dumb" mutation fuzzing can and can't find

Numbers from this machine:

- `victim_easy` (stack overflow on long input): 14 crashes in 15 s.
  Random mutation grows the seed length geometrically, so length-based
  bugs surface fast.
- `victim_medium` (NULL-deref on prefix `0xDE 0xAD`): 26000 execs in
  30 s, 0 crashes. The 2-byte magic prefix is hard to hit by random
  mutation — `1 in 65536` per shot. A coverage-guided fuzzer (AFL)
  observes the comparison and biases mutation toward the magic value
  in seconds.

This is exactly why **coverage-guided** beats **dumb-mutation** on
adversarial bugs. Our fuzzer is the dumb-mutation kind; instrumented
fuzzing is a separate (bigger) project.

## Why classifier sometimes says "null-deref" for a stack overflow

`siginfo.si_addr` is the faulting memory address. On a stack-smash
return-to-garbage where the corrupted return target is a non-canonical
address (high bits not all 0 or all 1), the CPU raises #GP, not #PF,
and `si_addr` is reported as 0. Our classifier reads 0 and says
"null-deref".

A smarter heuristic: also check rip's mapping. If rip is in a code
segment AND it's at a `ret` instruction AND fault_at=0, it's almost
certainly a control-flow hijack. Our simple version is *almost
right*. Real triage tools (`exploitable`, `afl-tmin`, etc.) do this
plus disassembly + register inspection.

## ptrace, in three calls

```c
PTRACE_TRACEME      // child: "trace me"
PTRACE_SETOPTIONS   // parent: enable e.g. TRACESYSGOOD
PTRACE_SYSCALL      // parent: continue until next syscall stop
PTRACE_CONT         // parent: continue until next signal
PTRACE_GETREGS      // parent: read tracee's registers
PTRACE_GETSIGINFO   // parent: read the siginfo_t of the current stop
```

That's basically the entire API. `strace`, `gdb`, `rr`, and `valgrind`
are all built on these primitives.

The biggest gotcha: when you attach to a child that just exec'd, you
get a SIGTRAP synthetic stop. You have to skip past it before waiting
for real signals. Our classifier learned that the hard way.

## What would make this "real"

- **Coverage-guided mutation**. Compile the target with
  `-fsanitize-coverage=trace-pc-guard` or use QEMU instrumentation.
  Maintain a global bitmap of edges hit; favor mutations that grow it.
- **Persistent-mode forkserver** (AFL's `__AFL_LOOP(1000)`). Spawn the
  target once, fork-exec inside the loop, save the per-exec cost. 100x
  speedup.
- **Smarter classifier**: disassemble around rip, examine register
  contents to distinguish heap-UAF from stack-UAF, etc.
- **Crash deduplication**: hash the call stack of each crash, only
  keep one representative per stack.
- **Corpus minimisation**: shrink each saved crash to the minimum
  size that still reproduces.

Each of those is one chunky weekend of work. They're not in scope
here — but the architecture supports adding them.
