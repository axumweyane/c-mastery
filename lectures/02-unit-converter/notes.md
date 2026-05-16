# Lecture 02 — Assembly observations

## `find_unit` lookup at -O2

GCC keeps the unit table base address in a callee-saved register (`r13`)
across the loop and uses `rbp` as the moving pointer. Because the `unit_t`
struct is 16 bytes (8B name pointer + 4B enum + padding + 8B factor =
24 ... actually 24, the loop stride is 24, not 16):

```asm
find_unit:
    lea     r13, UNITS[rip]    ; r13 = &UNITS[0]
    mov     r12, rdi           ; r12 = name (callee-saved across strcasecmp)
    mov     rbp, r13           ; rbp = iterator
    xor     ebx, ebx           ; i = 0
.L4:
    mov     rdi, QWORD PTR 0[rbp]   ; rdi = UNITS[i].name
    mov     rsi, r12                ; rsi = name
    call    strcasecmp@PLT
    test    eax, eax
    je      .L8                     ; match — return &UNITS[i]
    add     rbx, 1
    add     rbp, 24                 ; sizeof(unit_t) == 24 with padding
```

This is **a linear scan**, O(N). With only 16 units it's instant — a hash
or sorted table would actually be slower because of cache pressure. The
lecture on hash dictionaries (13) revisits when to upgrade.

## `parse_double` after `strtod`

```asm
    call    strtod@PLT          ; rax = parsed double (returned in xmm0)
    ; ... check end != s, walk trailing whitespace, check *end == '\0'
    ; ... check errno == ERANGE (via *__errno_location)
```

The `errno` check looks ugly in disassembly because `errno` is **not a
variable** — it's `(*__errno_location())`, a function call into thread-
local storage. That's why we save it across calls and recheck after
`strtod`. Never trust `errno` to survive an unrelated library call.

## "-40 C = -40 F" — the affine cancellation

```
F = (C * 9/5) + 32
F = (-40 * 9/5) + 32 = -72 + 32 = -40
```

The conversion is the only point on the linear function where input equals
output. Useful sanity test in `test.sh` — if you introduce a sign bug, this
catches it immediately.

## strtod failure modes we test

| Input         | `strtod` says...                                | We do  |
|---------------|------------------------------------------------|--------|
| `"abc"`       | `endptr == s`, no digits consumed              | reject |
| `"3.14xyz"`   | parses 3.14, `*endptr == 'x'`                  | reject |
| `"  3.14  "`  | skips leading WS; trailing WS we handle ourselves | accept |
| `"1e500"`     | `errno = ERANGE`, returns `HUGE_VAL`           | reject |
| `"1e-500"`    | `errno = ERANGE`, returns ~0                   | reject |
| `"inf"`/`"nan"` | parses successfully(!)                       | reject via `isnan/isinf` |
| `""`          | `endptr == s`                                  | reject |

This is why `atof` is unsafe — none of these failures are visible to its
caller.
