/*
 * calc.c — infix expression calculator using Dijkstra's shunting-yard.
 *
 * The pipeline:
 *   source string -> tokens -> shunting-yard -> RPN -> evaluator -> double
 *
 * Each stage is a tiny pass. The total program is ~500 lines of C and has
 * no allocations in the hot path: token stream, operator stack and output
 * queue all live in fixed-size automatic arrays on the C stack.
 *
 * Operator precedence:
 *   unary +/-      5  right
 *   ^              4  right
 *   * / %          3  left
 *   binary + -     2  left
 *
 * Build: see Makefile.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TOKENS 256

/* ---- token model ---- */

typedef enum {
    TK_NUM,        /* numeric literal */
    TK_OP,         /* operator or unary marker */
    TK_LPAREN,
    TK_RPAREN,
    TK_FUNC,       /* function name (sin, cos, ...) */
    TK_COMMA,      /* reserved — not used in this lecture, future-proofing */
} tk_kind_t;

typedef struct {
    tk_kind_t kind;
    /* For TK_NUM: numeric value.
     * For TK_OP: a single character in {'+', '-', '*', '/', '%', '^', 'u', 'm'}
     *            where 'u' is unary plus and 'm' is unary minus.
     * For TK_FUNC: the function name (NUL-terminated, short).
     * For TK_LPAREN / TK_RPAREN / TK_COMMA: no payload. */
    double  num;
    char    op;
    char    name[16];
} token_t;

/* ---- operator metadata ---- */

static int prec(char op)
{
    switch (op) {
        case 'u': case 'm':            return 5;
        case '^':                      return 4;
        case '*': case '/': case '%':  return 3;
        case '+': case '-':            return 2;
        default:                       return -1;
    }
}

static int right_assoc(char op)
{
    return op == '^' || op == 'u' || op == 'm';
}

/* ---- tokeniser ---- */

/* Token printing for error messages. */
static void tok_describe(const token_t *t, char buf[64])
{
    switch (t->kind) {
        case TK_NUM:    snprintf(buf, 64, "number %g", t->num);   return;
        case TK_OP:     snprintf(buf, 64, "operator %c", t->op);  return;
        case TK_LPAREN: snprintf(buf, 64, "'('");                 return;
        case TK_RPAREN: snprintf(buf, 64, "')'");                 return;
        case TK_FUNC:   snprintf(buf, 64, "function %s", t->name); return;
        case TK_COMMA:  snprintf(buf, 64, "','");                 return;
    }
}

/* Returns number of tokens emitted, or -1 on error. */
static int tokenise(const char *src, token_t out[], int max, char errbuf[128])
{
    int n = 0;
    const char *p = src;
    /* track previous token kind so we can detect unary vs binary +/- */
    int prev_value = 0;  /* did the previous token produce a value? */

    while (*p) {
        if (isspace((unsigned char)*p)) { p++; continue; }
        if (n >= max) { snprintf(errbuf, 128, "too many tokens"); return -1; }

        /* number */
        if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) {
            errno = 0;
            char *end = NULL;
            double v = strtod(p, &end);
            if (end == p) { snprintf(errbuf, 128, "bad number at '%s'", p); return -1; }
            if (errno == ERANGE) { snprintf(errbuf, 128, "number out of range"); return -1; }
            out[n].kind = TK_NUM;
            out[n].num  = v;
            n++;
            prev_value = 1;
            p = end;
            continue;
        }

        /* identifier (function or constant) */
        if (isalpha((unsigned char)*p) || *p == '_') {
            char ident[16] = {0};
            int  ilen = 0;
            while (ilen < 15 && (isalnum((unsigned char)*p) || *p == '_')) ident[ilen++] = *p++;
            ident[ilen] = '\0';

            /* constants — emitted as TK_NUM */
            if (strcmp(ident, "pi") == 0) {
                out[n].kind = TK_NUM; out[n].num = 3.14159265358979323846;
                n++; prev_value = 1; continue;
            }
            if (strcmp(ident, "e") == 0) {
                out[n].kind = TK_NUM; out[n].num = 2.71828182845904523536;
                n++; prev_value = 1; continue;
            }

            /* otherwise expect a function */
            out[n].kind = TK_FUNC;
            snprintf(out[n].name, sizeof out[n].name, "%s", ident);
            n++;
            prev_value = 0;
            continue;
        }

        /* parens */
        if (*p == '(') { out[n++] = (token_t){.kind = TK_LPAREN}; prev_value = 0; p++; continue; }
        if (*p == ')') { out[n++] = (token_t){.kind = TK_RPAREN}; prev_value = 1; p++; continue; }

        /* operators */
        if (strchr("+-*/%^", *p)) {
            char op = *p++;
            /* +/- become unary if no value preceded */
            if ((op == '+' || op == '-') && !prev_value) {
                op = (op == '+') ? 'u' : 'm';
            }
            out[n].kind = TK_OP;
            out[n].op   = op;
            n++;
            prev_value = 0;
            continue;
        }

        snprintf(errbuf, 128, "unexpected character '%c' (0x%02x)", *p, (unsigned)*p);
        return -1;
    }
    return n;
}

/* ---- shunting-yard ----
 *
 * Inputs:  tokens[0..n)
 * Outputs: rpn[0..*rpn_n)
 * Returns 0 on success, -1 on error (with reason in errbuf). */
static int shunting_yard(const token_t in[], int n,
                         token_t rpn[], int *rpn_n, int max,
                         char errbuf[128])
{
    /* operator stack — we re-use token_t slots */
    token_t st[MAX_TOKENS];
    int sp = 0;
    int rp = 0;

    for (int i = 0; i < n; i++) {
        const token_t *t = &in[i];

        if (t->kind == TK_NUM) {
            if (rp >= max) { snprintf(errbuf, 128, "rpn overflow"); return -1; }
            rpn[rp++] = *t;
        } else if (t->kind == TK_FUNC) {
            if (sp >= MAX_TOKENS) { snprintf(errbuf, 128, "operator stack overflow"); return -1; }
            st[sp++] = *t;
        } else if (t->kind == TK_OP) {
            while (sp > 0) {
                token_t *top = &st[sp - 1];
                if (top->kind == TK_LPAREN) break;
                if (top->kind == TK_FUNC) { rpn[rp++] = *top; sp--; continue; }
                if (top->kind != TK_OP)   break;
                int p1 = prec(top->op);
                int p2 = prec(t->op);
                int la = !right_assoc(t->op);
                if ((la && p1 >= p2) || (!la && p1 > p2)) {
                    rpn[rp++] = *top; sp--;
                } else break;
            }
            if (sp >= MAX_TOKENS) { snprintf(errbuf, 128, "operator stack overflow"); return -1; }
            st[sp++] = *t;
        } else if (t->kind == TK_LPAREN) {
            if (sp >= MAX_TOKENS) { snprintf(errbuf, 128, "operator stack overflow"); return -1; }
            st[sp++] = *t;
        } else if (t->kind == TK_RPAREN) {
            int matched = 0;
            while (sp > 0) {
                token_t top = st[--sp];
                if (top.kind == TK_LPAREN) { matched = 1; break; }
                rpn[rp++] = top;
            }
            if (!matched) { snprintf(errbuf, 128, "mismatched ')'"); return -1; }
            /* if the new top of stack is a function, pop it to output too */
            if (sp > 0 && st[sp - 1].kind == TK_FUNC) {
                rpn[rp++] = st[--sp];
            }
        }
    }
    while (sp > 0) {
        token_t top = st[--sp];
        if (top.kind == TK_LPAREN) { snprintf(errbuf, 128, "mismatched '('"); return -1; }
        rpn[rp++] = top;
    }
    *rpn_n = rp;
    return 0;
}

/* ---- RPN evaluator ---- */

static int apply_func(const char *name, double a, double *out, char errbuf[128])
{
    if (strcmp(name, "sin")  == 0) { *out = sin(a);  return 0; }
    if (strcmp(name, "cos")  == 0) { *out = cos(a);  return 0; }
    if (strcmp(name, "tan")  == 0) { *out = tan(a);  return 0; }
    if (strcmp(name, "sqrt") == 0) { *out = sqrt(a); return 0; }
    if (strcmp(name, "log")  == 0) { *out = log10(a); return 0; }
    if (strcmp(name, "ln")   == 0) { *out = log(a);  return 0; }
    if (strcmp(name, "exp")  == 0) { *out = exp(a);  return 0; }
    if (strcmp(name, "abs")  == 0) { *out = fabs(a); return 0; }
    snprintf(errbuf, 128, "unknown function '%s'", name);
    return -1;
}

static int eval_rpn(const token_t rpn[], int n, double *out, char errbuf[128])
{
    double st[MAX_TOKENS];
    int sp = 0;

    for (int i = 0; i < n; i++) {
        const token_t *t = &rpn[i];
        if (t->kind == TK_NUM) {
            if (sp >= MAX_TOKENS) { snprintf(errbuf, 128, "value stack overflow"); return -1; }
            st[sp++] = t->num;
        } else if (t->kind == TK_OP) {
            char op = t->op;
            if (op == 'u' || op == 'm') {
                if (sp < 1) { snprintf(errbuf, 128, "unary op missing operand"); return -1; }
                double a = st[sp - 1];
                st[sp - 1] = (op == 'm') ? -a : a;
            } else {
                if (sp < 2) { snprintf(errbuf, 128, "binary op missing operands"); return -1; }
                double b = st[--sp];
                double a = st[--sp];
                double r;
                switch (op) {
                    case '+': r = a + b; break;
                    case '-': r = a - b; break;
                    case '*': r = a * b; break;
                    case '/': r = a / b; break;
                    case '%': r = fmod(a, b); break;
                    case '^': r = pow(a, b); break;
                    default:
                        snprintf(errbuf, 128, "unknown operator '%c'", op);
                        return -1;
                }
                st[sp++] = r;
            }
        } else if (t->kind == TK_FUNC) {
            if (sp < 1) { snprintf(errbuf, 128, "function '%s' missing argument", t->name); return -1; }
            if (apply_func(t->name, st[sp - 1], &st[sp - 1], errbuf) < 0) return -1;
        } else {
            char buf[64]; tok_describe(t, buf);
            snprintf(errbuf, 128, "unexpected token in rpn: %s", buf);
            return -1;
        }
    }
    if (sp != 1) { snprintf(errbuf, 128, "expression did not reduce to a single value"); return -1; }
    *out = st[0];
    return 0;
}

/* ---- public entry: evaluate one expression string ---- */
static int eval_expr(const char *src, double *out, char errbuf[128])
{
    token_t tokens[MAX_TOKENS];
    token_t rpn[MAX_TOKENS];

    int n = tokenise(src, tokens, MAX_TOKENS, errbuf);
    if (n < 0) return -1;
    if (n == 0) { snprintf(errbuf, 128, "empty expression"); return -1; }

    int rn = 0;
    if (shunting_yard(tokens, n, rpn, &rn, MAX_TOKENS, errbuf) < 0) return -1;

    return eval_rpn(rpn, rn, out, errbuf);
}

/* ---- REPL ---- */
static int run_repl(void)
{
    char line[1024];
    while (fgets(line, sizeof line, stdin)) {
        /* trim trailing newline */
        size_t L = strlen(line);
        while (L > 0 && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = '\0';
        if (L == 0) continue;
        if (strcmp(line, "quit") == 0 || strcmp(line, "exit") == 0) break;

        double r;
        char err[128] = {0};
        if (eval_expr(line, &r, err) < 0) {
            fprintf(stderr, "error: %s\n", err);
            continue;
        }
        if (isinf(r))      fputs("warning: result is infinite\n", stderr);
        else if (isnan(r)) fputs("warning: result is NaN\n",      stderr);
        printf("%.10g\n", r);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 1) return run_repl();

    /* Join argv[1..] with spaces, in case the shell split the expression. */
    char buf[1024] = {0};
    size_t off = 0;
    for (int i = 1; i < argc; i++) {
        size_t L = strlen(argv[i]);
        if (off + L + 2 > sizeof buf) { fputs("expression too long\n", stderr); return 1; }
        if (i > 1) buf[off++] = ' ';
        memcpy(buf + off, argv[i], L);
        off += L;
    }
    buf[off] = '\0';

    double r;
    char err[128] = {0};
    if (eval_expr(buf, &r, err) < 0) {
        fprintf(stderr, "error: %s\n", err);
        return 2;
    }
    if (isinf(r))      fputs("warning: result is infinite\n", stderr);
    else if (isnan(r)) fputs("warning: result is NaN\n",      stderr);
    printf("%.10g\n", r);
    return 0;
}
