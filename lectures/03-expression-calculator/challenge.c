/*
 * challenge.c — calculator with variables.
 *
 *   $ ./calc_vars
 *   > x = 10
 *   10
 *   > y = x * x
 *   100
 *   > sqrt(y) + x
 *   20
 *   > vars            (list defined variables)
 *   > quit
 *
 * Variables are stored in a tiny hash table (linear probing, 64 buckets).
 * Reuses the shunting-yard core from calc.c by including the source — we
 * keep the file self-contained for lecture purposes.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>   /* isatty, fileno */

/* ---- variable store ---- */

#define VAR_BUCKETS 64
typedef struct {
    char   name[32];
    double value;
    int    used;
} var_t;

static var_t g_vars[VAR_BUCKETS];

static unsigned hash_name(const char *s)
{
    unsigned h = 2166136261u;             /* FNV-1a 32-bit */
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

static var_t *var_lookup(const char *name, int create)
{
    unsigned h = hash_name(name) % VAR_BUCKETS;
    for (unsigned probe = 0; probe < VAR_BUCKETS; probe++) {
        unsigned i = (h + probe) % VAR_BUCKETS;
        if (!g_vars[i].used) {
            if (!create) return NULL;
            snprintf(g_vars[i].name, sizeof g_vars[i].name, "%s", name);
            g_vars[i].used = 1;
            return &g_vars[i];
        }
        if (strcmp(g_vars[i].name, name) == 0) return &g_vars[i];
    }
    return NULL;  /* table full */
}

/* ---- tokenisation + shunting-yard (same as calc.c, with TK_VAR added) ---- */

#define MAX_TOKENS 256

typedef enum { TK_NUM, TK_OP, TK_LPAREN, TK_RPAREN, TK_FUNC, TK_VAR } tk_kind_t;

typedef struct {
    tk_kind_t kind;
    double    num;
    char      op;
    char      name[32];
} token_t;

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
static int right_assoc(char op) { return op == '^' || op == 'u' || op == 'm'; }

static int tokenise(const char *src, token_t out[], int max, char errbuf[128])
{
    int n = 0;
    const char *p = src;
    int prev_value = 0;

    while (*p) {
        if (isspace((unsigned char)*p)) { p++; continue; }
        if (n >= max) { snprintf(errbuf, 128, "too many tokens"); return -1; }

        if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) {
            errno = 0;
            char *end = NULL;
            double v = strtod(p, &end);
            if (end == p)         { snprintf(errbuf, 128, "bad number"); return -1; }
            if (errno == ERANGE)  { snprintf(errbuf, 128, "number out of range"); return -1; }
            out[n].kind = TK_NUM; out[n].num = v;
            n++; prev_value = 1; p = end; continue;
        }
        if (isalpha((unsigned char)*p) || *p == '_') {
            char id[32] = {0}; int L = 0;
            while (L < 31 && (isalnum((unsigned char)*p) || *p == '_')) id[L++] = *p++;
            if (strcmp(id, "pi") == 0) { out[n].kind = TK_NUM; out[n].num = 3.14159265358979323846; n++; prev_value=1; continue; }
            if (strcmp(id, "e")  == 0) { out[n].kind = TK_NUM; out[n].num = 2.71828182845904523536; n++; prev_value=1; continue; }
            /* function if followed by '(' (skipping whitespace), else variable */
            const char *q = p;
            while (isspace((unsigned char)*q)) q++;
            if (*q == '(') {
                out[n].kind = TK_FUNC;
                snprintf(out[n].name, sizeof out[n].name, "%s", id);
                n++; prev_value = 0;
            } else {
                out[n].kind = TK_VAR;
                snprintf(out[n].name, sizeof out[n].name, "%s", id);
                n++; prev_value = 1;
            }
            continue;
        }
        if (*p == '(') { out[n++] = (token_t){.kind = TK_LPAREN}; prev_value = 0; p++; continue; }
        if (*p == ')') { out[n++] = (token_t){.kind = TK_RPAREN}; prev_value = 1; p++; continue; }
        if (strchr("+-*/%^", *p)) {
            char op = *p++;
            if ((op == '+' || op == '-') && !prev_value) op = (op == '+') ? 'u' : 'm';
            out[n].kind = TK_OP; out[n].op = op; n++; prev_value = 0;
            continue;
        }
        snprintf(errbuf, 128, "unexpected char '%c'", *p);
        return -1;
    }
    return n;
}

static int shunting_yard(const token_t in[], int n, token_t rpn[], int *rn, int max, char errbuf[128])
{
    token_t st[MAX_TOKENS]; int sp = 0, rp = 0;
    for (int i = 0; i < n; i++) {
        const token_t *t = &in[i];
        if (t->kind == TK_NUM || t->kind == TK_VAR) {
            if (rp >= max) { snprintf(errbuf,128,"overflow"); return -1; }
            rpn[rp++] = *t;
        } else if (t->kind == TK_FUNC) {
            st[sp++] = *t;
        } else if (t->kind == TK_OP) {
            while (sp > 0) {
                token_t *top = &st[sp-1];
                if (top->kind == TK_LPAREN) break;
                if (top->kind == TK_FUNC)   { rpn[rp++] = *top; sp--; continue; }
                if (top->kind != TK_OP)     break;
                int p1 = prec(top->op), p2 = prec(t->op);
                int la = !right_assoc(t->op);
                if ((la && p1 >= p2) || (!la && p1 > p2)) { rpn[rp++] = *top; sp--; }
                else break;
            }
            st[sp++] = *t;
        } else if (t->kind == TK_LPAREN) {
            st[sp++] = *t;
        } else if (t->kind == TK_RPAREN) {
            int matched = 0;
            while (sp > 0) {
                token_t top = st[--sp];
                if (top.kind == TK_LPAREN) { matched = 1; break; }
                rpn[rp++] = top;
            }
            if (!matched) { snprintf(errbuf,128,"mismatched ')'"); return -1; }
            if (sp > 0 && st[sp-1].kind == TK_FUNC) { rpn[rp++] = st[--sp]; }
        }
    }
    while (sp > 0) {
        token_t top = st[--sp];
        if (top.kind == TK_LPAREN) { snprintf(errbuf,128,"mismatched '('"); return -1; }
        rpn[rp++] = top;
    }
    *rn = rp;
    return 0;
}

static int call_func(const char *name, double a, double *r, char errbuf[128])
{
    if (strcmp(name,"sin")==0)  { *r = sin(a);  return 0; }
    if (strcmp(name,"cos")==0)  { *r = cos(a);  return 0; }
    if (strcmp(name,"tan")==0)  { *r = tan(a);  return 0; }
    if (strcmp(name,"sqrt")==0) { *r = sqrt(a); return 0; }
    if (strcmp(name,"log")==0)  { *r = log10(a); return 0; }
    if (strcmp(name,"ln")==0)   { *r = log(a);  return 0; }
    if (strcmp(name,"exp")==0)  { *r = exp(a);  return 0; }
    if (strcmp(name,"abs")==0)  { *r = fabs(a); return 0; }
    snprintf(errbuf,128,"unknown function '%s'", name);
    return -1;
}

static int eval_rpn(const token_t rpn[], int n, double *out, char errbuf[128])
{
    double st[MAX_TOKENS]; int sp = 0;
    for (int i = 0; i < n; i++) {
        const token_t *t = &rpn[i];
        if (t->kind == TK_NUM) { st[sp++] = t->num; continue; }
        if (t->kind == TK_VAR) {
            var_t *v = var_lookup(t->name, 0);
            if (!v) { snprintf(errbuf,128,"undefined variable '%s'", t->name); return -1; }
            st[sp++] = v->value; continue;
        }
        if (t->kind == TK_OP) {
            char op = t->op;
            if (op == 'u' || op == 'm') {
                if (sp < 1) { snprintf(errbuf,128,"unary missing operand"); return -1; }
                st[sp-1] = (op == 'm') ? -st[sp-1] : st[sp-1];
            } else {
                if (sp < 2) { snprintf(errbuf,128,"binary missing operands"); return -1; }
                double b = st[--sp], a = st[--sp], r;
                switch (op) {
                    case '+': r = a+b; break;
                    case '-': r = a-b; break;
                    case '*': r = a*b; break;
                    case '/': r = a/b; break;
                    case '%': r = fmod(a,b); break;
                    case '^': r = pow(a,b); break;
                    default:  snprintf(errbuf,128,"bad op"); return -1;
                }
                st[sp++] = r;
            }
            continue;
        }
        if (t->kind == TK_FUNC) {
            if (sp < 1) { snprintf(errbuf,128,"func missing arg"); return -1; }
            if (call_func(t->name, st[sp-1], &st[sp-1], errbuf) < 0) return -1;
            continue;
        }
        snprintf(errbuf,128,"bad token"); return -1;
    }
    if (sp != 1) { snprintf(errbuf,128,"expression didn't reduce to one value"); return -1; }
    *out = st[0];
    return 0;
}

static int eval_expr_str(const char *src, double *out, char errbuf[128])
{
    token_t tok[MAX_TOKENS], rpn[MAX_TOKENS];
    int n = tokenise(src, tok, MAX_TOKENS, errbuf);
    if (n < 0) return -1;
    if (n == 0) { snprintf(errbuf,128,"empty"); return -1; }
    int rn = 0;
    if (shunting_yard(tok, n, rpn, &rn, MAX_TOKENS, errbuf) < 0) return -1;
    return eval_rpn(rpn, rn, out, errbuf);
}

/* Detect `<name> = <expr>` and split. Returns 1 if assignment, 0 if not,
 * -1 on syntactic error inside the lhs. */
static int parse_assignment(const char *line, char varbuf[32], const char **rhs)
{
    const char *p = line;
    while (isspace((unsigned char)*p)) p++;
    if (!isalpha((unsigned char)*p) && *p != '_') return 0;
    int L = 0;
    while (L < 31 && (isalnum((unsigned char)*p) || *p == '_')) varbuf[L++] = *p++;
    varbuf[L] = '\0';
    while (isspace((unsigned char)*p)) p++;
    if (*p != '=') return 0;
    /* must NOT be '==' (we don't support equality, but just in case) */
    if (p[1] == '=') return 0;
    p++;
    *rhs = p;
    return 1;
}

int main(void)
{
    char line[1024];
    int tty = isatty(fileno(stdin));
    if (tty) puts("variables: x = 1+1. type 'vars', 'quit'.");

    while (1) {
        if (tty) { fputs("> ", stdout); fflush(stdout); }
        if (!fgets(line, sizeof line, stdin)) { if (tty) putchar('\n'); break; }
        size_t L = strlen(line);
        while (L > 0 && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = '\0';
        if (L == 0) continue;
        if (strcmp(line, "quit") == 0 || strcmp(line, "exit") == 0) break;
        if (strcmp(line, "vars") == 0) {
            for (int i = 0; i < VAR_BUCKETS; i++)
                if (g_vars[i].used) printf("  %s = %.10g\n", g_vars[i].name, g_vars[i].value);
            continue;
        }

        char vname[32];
        const char *rhs = NULL;
        char err[128] = {0};

        int is_assign = parse_assignment(line, vname, &rhs);
        if (is_assign) {
            double v;
            if (eval_expr_str(rhs, &v, err) < 0) {
                fprintf(stderr, "error: %s\n", err); continue;
            }
            var_t *slot = var_lookup(vname, 1);
            if (!slot) { fputs("error: variable table full\n", stderr); continue; }
            slot->value = v;
            printf("%.10g\n", v);
        } else {
            double v;
            if (eval_expr_str(line, &v, err) < 0) {
                fprintf(stderr, "error: %s\n", err); continue;
            }
            printf("%.10g\n", v);
        }
    }
    return 0;
}
