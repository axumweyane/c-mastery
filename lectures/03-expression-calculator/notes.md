# Lecture 03 — Notes

## Shunting-yard in one diagram

```
infix:    3 + 4 * 2
tokens:   3 + 4 * 2
output:   3
          3
          3 4
          3 4
          3 4 2 *      (we popped * because new + has lower prec)
          3 4 2 * +
RPN:      3 4 2 * +    ; evaluates: (4*2)=8, (3+8)=11
```

## Why a stack of operators?

When a new operator arrives, the question is "should the operators already
on the stack be applied first?". They should be applied first iff they bind
tighter than the new one — i.e. they have higher precedence (or equal
precedence, for left-associative ops).

That's literally the loop body in `shunting_yard()`:

```c
while (top is operator with prec_top >= prec_new   // left-assoc
       || top is operator with prec_top  > prec_new  // right-assoc
       || top is a function)
    pop top to output
push new op
```

## Right-associativity of `^`

`2^3^2` should be `2^(3^2) = 2^9 = 512`, not `(2^3)^2 = 64`. So when the new
operator is `^` (right-assoc), we pop only **strictly higher** precedence
operators, not equal ones. That tiny `>=` vs `>` distinction is the whole
right-assoc story.

## Unary minus

Three approaches:

1. **Recursive-descent parser.** Easy — unary is just a prefix rule.
2. **Shunting-yard with separate unary token.** What we do here. The
   tokeniser tracks "did the previous token produce a value?" and turns
   a `-` into `m` (unary minus) if not. Then `prec('m')` is the highest.
3. **Insert a literal `0` before every unary `-`.** `-x` becomes `0-x`.
   Cute but fails on `2^-3`.

## IEEE-754 friendliness

```bash
$ ./calc "1/0"
warning: result is infinite
inf

$ ./calc "sqrt(-1)"
warning: result is NaN
nan
```

We **deliberately** don't reject these. `1/0` doesn't crash on modern
hardware — the FPU produces a `+inf` and signals a flag. Treating it as an
error would be C-on-Pascal — go with the grain of the platform, print a
warning, return the value.

If the user wants strict math, they can `feenableexcept(FE_DIVBYZERO)` and
have SIGFPE delivered. We don't, on purpose.

## Stack discipline

Both stacks (operator + value) live in **fixed-size automatic arrays**
sized to `MAX_TOKENS`. No `malloc`. This is why the program is Valgrind-
clean: nothing is allocated on the heap.

Recursion depth = 0. Stack depth on the C side is constant. This is good
hygiene for a calculator. The capstone shell (`kirsh`) and the HTTP server
will need heap allocation; the calculator doesn't.

## Asm flavour

GCC compiles `pow(a, b)` (the `^` operator) into a literal `call pow@PLT` —
it doesn't inline the math. `sqrt`, by contrast, gets folded into the
`sqrtsd` instruction at -O2 when GCC can prove the argument is non-negative
(it can't at runtime here, so we keep the libcall).
