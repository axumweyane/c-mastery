# Lecture 01 — Assembly observations

All numbers from this machine (Ubuntu 24.04, GCC 13.3.0, `-O2 -masm=intel`).

## Binary sizes

| Binary           | Bytes  | Note                                |
|------------------|-------:|-------------------------------------|
| `hello`          | 19184  | dynamically linked against libc     |
| `challenge`      | 20136  | argv handling adds a few hundred B  |
| `hello_nostdlib` | 9136   | static, no libc, no runtime         |

The dynamically-linked binary is only ~10 KB larger because libc is **not**
copied in — the binary just records "I need libc.so.6" and the loader fills
it in at runtime. With `ldd ./hello` you can see this.

## `hello.c` at -O2

```asm
main:
    endbr64                     ; Intel CET landing pad
    sub     rsp, 8              ; align stack to 16 before call
    lea     rsi, .LC0[rip]      ; rsi = "Hello, World!\n"
    mov     edi, 2              ; edi = ??? — see below
    xor     eax, eax            ; eax = 0 (no vector regs in this call)
    call    __printf_chk@PLT    ; FORTIFY_SOURCE wrapper, not printf!
```

Two things to notice:

1. **`__printf_chk`, not `printf`.** Ubuntu's `<stdio.h>` redirects `printf`
   to `__printf_chk` when `_FORTIFY_SOURCE` is set (it is, by default, on
   Ubuntu's GCC). The wrapper does extra buffer-overflow checks on `%s`,
   `%n`, etc. To see plain `printf`, build with `-D_FORTIFY_SOURCE=0`.

2. **`mov edi, 2`.** The first argument to `__printf_chk` is a *flag*
   (the `__USE_FORTIFY_LEVEL`), not the format string. The format string
   is in `rsi`, the second argument. For plain `printf`, it would be in
   `rdi` — the System V AMD64 ABI puts integer/pointer args in
   `rdi, rsi, rdx, rcx, r8, r9`, in that order.

3. **`xor eax, eax`.** Variadic functions on AMD64 use `al` as a count of
   how many XMM (vector) registers contain floating-point args. Zero
   means "I passed no floats", which is true for our call.

## `hello_nostdlib` disassembly (the whole program!)

```
401000:  endbr64
401004:  mov    edx, 0x402000              ; p = &msg
40100b:  nop    DWORD PTR [rax+0x0]        ; alignment padding
401010:  add    rdx, 1                     ; my_strlen loop
401014:  cmp    BYTE PTR [rdx], 0
401017:  jne    401010
401019:  mov    eax, 0x1                   ; rax = SYS_write (1)
40101e:  sub    rdx, 0x402000              ; rdx = length
401025:  mov    esi, 0x402000              ; rsi = buf
40102a:  mov    rdi, rax                   ; rdi = fd = 1 (lucky reuse of rax!)
40102d:  syscall                           ; write(1, buf, len)
40102f:  mov    eax, 0x3c                  ; rax = SYS_exit (60)
401034:  xor    edi, edi                   ; rdi = 0
401036:  syscall                           ; exit(0)
```

That's the **entire program**: 22 instructions, no libc, no `_init`, no
`atexit`, no stdio buffering. This is why `printf` is convenient but not
magic — under the hood it's `write(2)` plus a lot of helpful bookkeeping
(format parsing, line buffering, locale, FORTIFY checks).

A neat little optimisation the compiler found: after `mov eax, 1` (the
syscall number for write) and the syscall itself, `rax` holds the return
value (bytes written = 14), but right before the syscall it copies `rax`
into `rdi` (`mov rdi, rax`). It's reusing the `1` we put in `rax` as our
`fd=1` (stdout). Saves a `mov edi, 1`.

## Try yourself

```bash
make stages              # see the four compilation phases
make asm                 # produces hello.s in Intel syntax
objdump -d -M intel hello | less     # full disassembly
strace -e write,exit ./hello_nostdlib  # only TWO syscalls
strace -e write ./hello                # many more — libc setup
```

## Takeaway

`printf("Hello, World!\n")` ultimately boils down to **one** `write(2)`
syscall — everything else (the format machinery, the FORTIFY check, the
line-buffered FILE* abstraction, the libc init / fini) is convenience
the standard library bolts on. Knowing that lets you reason about C the
way the machine does.
