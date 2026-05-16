/*
 * challenge.c — interactive REPL for the unit converter.
 *
 *   $ ./convert_repl
 *   convert> 100 c f
 *   100.0000 °C = 212.0000 °F
 *   convert> _ k
 *   error: _ recall requires same dimension as previous result
 *   convert> 5 km mi
 *   5.0000 km = 3.1069 mi
 *   convert> _ ft
 *   3.1069 mi = 16404.1995 ft        # _ recalls the last RESULT
 *   convert> quit
 *
 * Reads one line at a time. Uses fgets (NEVER gets()). No dynamic allocation
 * in the hot path — fixed input buffer. EOF (Ctrl-D) cleanly exits.
 *
 * Re-uses the conversion logic from convert.c by linking convert_core.o.
 * To keep the file self-contained for the lecture, the core helpers are
 * compiled from convert.c via the Makefile (see lib build there).
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>   /* strcasecmp */
#include <unistd.h>    /* isatty, fileno */

/* Forward declarations of the helpers we share with convert.c. We keep them
 * static-equivalent by declaring them inside this translation unit and
 * compiling a dedicated convert_core.c (extracted via the Makefile). For the
 * lecture we duplicate just enough to keep the file independently readable. */

typedef enum { DIM_LENGTH, DIM_WEIGHT, DIM_TEMP, DIM__N } dim_t;

typedef struct {
    const char *name;
    dim_t       dim;
    double      factor;
} unit_t;

static const unit_t UNITS[] = {
    { "m",  DIM_LENGTH, 1.0          }, { "km", DIM_LENGTH, 1000.0       },
    { "cm", DIM_LENGTH, 0.01         }, { "mm", DIM_LENGTH, 0.001        },
    { "in", DIM_LENGTH, 0.0254       }, { "ft", DIM_LENGTH, 0.3048       },
    { "yd", DIM_LENGTH, 0.9144       }, { "mi", DIM_LENGTH, 1609.344     },
    { "g",  DIM_WEIGHT, 1.0          }, { "kg", DIM_WEIGHT, 1000.0       },
    { "mg", DIM_WEIGHT, 0.001        }, { "lb", DIM_WEIGHT, 453.59237    },
    { "oz", DIM_WEIGHT, 28.349523125 },
    { "c",  DIM_TEMP,   0.0          }, { "f",  DIM_TEMP,   0.0          },
    { "k",  DIM_TEMP,   0.0          },
};
static const size_t N_UNITS = sizeof(UNITS) / sizeof(UNITS[0]);

static const unit_t *find_unit(const char *name)
{
    for (size_t i = 0; i < N_UNITS; i++)
        if (strcasecmp(UNITS[i].name, name) == 0) return &UNITS[i];
    return NULL;
}

static int parse_double(const char *s, double *out)
{
    if (s == NULL || *s == '\0') return -1;
    errno = 0;
    char *end = NULL;
    double v = strtod(s, &end);
    if (end == s) return -1;
    while (*end != '\0' && isspace((unsigned char)*end)) end++;
    if (*end != '\0') return -1;
    if (errno == ERANGE || isnan(v) || isinf(v)) return -1;
    *out = v;
    return 0;
}

static double temp_to_k(const char *u, double v)
{
    if (strcasecmp(u, "c") == 0) return v + 273.15;
    if (strcasecmp(u, "f") == 0) return (v - 32.0) * 5.0 / 9.0 + 273.15;
    return v;
}
static double temp_from_k(const char *u, double k)
{
    if (strcasecmp(u, "c") == 0) return k - 273.15;
    if (strcasecmp(u, "f") == 0) return (k - 273.15) * 9.0 / 5.0 + 32.0;
    return k;
}

static const char *tsym(const char *u)
{
    return (u[0] == 'k') ? "K" : (u[0] == 'c') ? "°C" : "°F";
}

static int convert_once(double value, const unit_t *from, const unit_t *to, double *out)
{
    if (from->dim != to->dim) return -1;
    if (from->dim == DIM_TEMP) {
        double k = temp_to_k(from->name, value);
        *out = temp_from_k(to->name, k);
    } else {
        *out = (value * from->factor) / to->factor;
    }
    return 0;
}

/* Tokenise: split on whitespace, max 3 tokens. Returns count. */
static int tokenise(char *line, char *tok[3])
{
    int n = 0;
    char *save = NULL;
    for (char *p = strtok_r(line, " \t\r\n", &save); p && n < 3;
         p = strtok_r(NULL, " \t\r\n", &save)) {
        tok[n++] = p;
    }
    return n;
}

int main(void)
{
    char line[256];
    double last_result = 0.0;
    const unit_t *last_to = NULL;
    int have_last = 0;

    int tty = isatty(fileno(stdin));
    if (tty) puts("type 'help' for commands, 'quit' to exit");

    for (;;) {
        if (tty) { fputs("convert> ", stdout); fflush(stdout); }
        if (fgets(line, sizeof line, stdin) == NULL) {
            if (tty) putchar('\n');
            break;
        }

        char *tok[3] = {0};
        int n = tokenise(line, tok);
        if (n == 0) continue;

        if (strcmp(tok[0], "quit") == 0 || strcmp(tok[0], "exit") == 0) break;
        if (strcmp(tok[0], "help") == 0) {
            puts("  <value> <from> <to>     convert");
            puts("  _ <to>                  reuse last result as input");
            puts("  list                    show known units");
            puts("  quit                    exit");
            continue;
        }
        if (strcmp(tok[0], "list") == 0) {
            for (size_t i = 0; i < N_UNITS; i++) printf("%s ", UNITS[i].name);
            putchar('\n');
            continue;
        }

        double value;
        const unit_t *from;
        if (strcmp(tok[0], "_") == 0) {
            if (!have_last) { fputs("error: no previous result\n", stderr); continue; }
            if (n != 2)     { fputs("usage: _ <to>\n", stderr);             continue; }
            value = last_result;
            from  = last_to;
            tok[2] = tok[1];           /* shift "to" into position */
            tok[1] = (char *)from->name; /* not used after this */
            n = 3;
        } else {
            if (n != 3) { fputs("usage: <value> <from> <to>\n", stderr); continue; }
            if (parse_double(tok[0], &value) < 0) {
                fprintf(stderr, "error: bad number '%s'\n", tok[0]); continue;
            }
            from = find_unit(tok[1]);
            if (!from) { fprintf(stderr, "error: unknown unit '%s'\n", tok[1]); continue; }
        }

        const unit_t *to = find_unit(tok[2]);
        if (!to) { fprintf(stderr, "error: unknown unit '%s'\n", tok[2]); continue; }

        double r;
        if (convert_once(value, from, to, &r) < 0) {
            fputs("error: dimension mismatch\n", stderr); continue;
        }
        if (from->dim == DIM_TEMP)
            printf("%.4f %s = %.4f %s\n", value, tsym(from->name), r, tsym(to->name));
        else
            printf("%.4f %s = %.4f %s\n", value, from->name, r, to->name);

        last_result = r;
        last_to     = to;
        have_last   = 1;
    }
    return 0;
}
