# Lecture 03 — Expression Calculator (shunting-yard)

## Goal

Build a small calculator that evaluates expressions like:

```
3 + 4 * 2 / (1 - 5) ^ 2 ^ 3      # = 3.0001... (right-assoc ^)
-2^2                              # = 4    (see "convention" note below)
sin(pi / 2) + log(e)              # = 1 + 1 = 2
```

### Convention: unary minus and `^`

Two valid conventions exist:

- **Mathematician / Python**: `-x^2` means `-(x^2)`. So `-2^2 = -4`.
- **Calculator / BASIC / Excel / MATLAB**: `-x^2` means `(-x)^2`. So `-2^2 = 4`.

We pick the **calculator convention** (unary minus higher precedence than `^`).
This makes `2 ^ -3 = 0.125` work too. If you want the math convention, drop
unary's precedence below `^` — at which point you really want a recursive-
descent parser, not shunting-yard.

To do this we need **operator precedence** and **left/right associativity**.
The classic way to handle that without writing a recursive-descent parser
is **Dijkstra's Shunting-Yard algorithm**: it converts an infix expression
to a postfix (RPN) expression using two stacks, then evaluates the RPN.

## Recommended viewing

- **Computerphile — "Reverse Polish & The Stack"**
  <https://www.youtube.com/watch?v=7ha78yWRDlE>
- **Jacob Sorber — "Stacks and queues in C"**
  <https://www.youtube.com/watch?v=oP3I-anyc6c>
- **CS50 — Week 5 (data structures)**.

## Operators supported

| Op       | Prec | Assoc | Notes                          |
|----------|-----:|-------|--------------------------------|
| `+ -` (binary)  | 2 | L | addition / subtraction         |
| `* / %`         | 3 | L | multiply / divide / mod        |
| `^`             | 4 | R | exponentiation (right-assoc!)  |
| `+ -` (unary)   | 5 | R | unary plus / minus             |
| `( )`           | — | — | grouping                       |

Functions: `sin`, `cos`, `tan`, `sqrt`, `log`, `ln`, `exp`, `abs`
Constants: `pi`, `e`

## Shunting-yard, in one sentence

> Push operators onto a stack; whenever a higher-or-equal-precedence operator
> is already on top (for left-assoc ops), pop it to the output queue first.

The full algorithm including parentheses, unary ops, and functions is in
`calc.c`. Read the comments; they explain every line.

## Build / test

```bash
make
./calc "1 + 2 * 3"
echo $?                # 0
./calc "(2+3)*4"
./calc "sin(pi/2)"
./calc                 # REPL mode

./test.sh              # 40+ acceptance checks
```

## Error handling

| Input              | Behaviour              | Exit code |
|--------------------|------------------------|-----------|
| Empty expression   | "empty expression"     | 2         |
| `1 + + 2`          | "unexpected operator"  | 2         |
| `(1 + 2`           | "mismatched parens"    | 2         |
| `1 + foo`          | "unknown identifier"   | 2         |
| `1 / 0`            | result is `inf`, warning | 0       |
| `sqrt(-1)`         | result is `nan`, warning | 0       |
| `1e500`            | parse error (overflow) | 2         |

We **don't** crash on division by zero — IEEE-754 gives you `inf` for
that and `nan` for `sqrt(-1)`; the calculator passes those through and
prints a warning to stderr.

## Challenge variant

`challenge.c` extends the calculator with **variables** (`x = 10; x*2`)
and uses a small hash table keyed by name. Same shunting-yard core,
different tokenizer.
