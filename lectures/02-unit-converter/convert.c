/*
 * convert.c — unit converter with proper input validation.
 *
 * Usage:
 *   convert <value> <from-unit> <to-unit>
 *   convert --list
 *   convert --help
 *
 * Exit codes:
 *   0  success
 *   1  usage error (wrong number/shape of args)
 *   2  bad input (unknown unit, unparseable number, dimension mismatch)
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>   /* strcasecmp (POSIX) */

typedef enum { DIM_LENGTH, DIM_WEIGHT, DIM_TEMP, DIM__N } dim_t;

typedef struct {
    const char *name;
    dim_t       dim;
    /* For non-temperature units: value_in_si = input * factor.
     * SI base unit is meter (length), gram (weight), kelvin (temp). */
    double      factor;
} unit_t;

/* Length expressed in metres; weight expressed in grams. Temperature is
 * handled separately because it's affine (offset), not linear. */
static const unit_t UNITS[] = {
    /* length (SI = m) */
    { "m",  DIM_LENGTH, 1.0          },
    { "km", DIM_LENGTH, 1000.0       },
    { "cm", DIM_LENGTH, 0.01         },
    { "mm", DIM_LENGTH, 0.001        },
    { "in", DIM_LENGTH, 0.0254       },
    { "ft", DIM_LENGTH, 0.3048       },
    { "yd", DIM_LENGTH, 0.9144       },
    { "mi", DIM_LENGTH, 1609.344     },
    /* weight (SI = g) */
    { "g",  DIM_WEIGHT, 1.0          },
    { "kg", DIM_WEIGHT, 1000.0       },
    { "mg", DIM_WEIGHT, 0.001        },
    { "lb", DIM_WEIGHT, 453.59237    },
    { "oz", DIM_WEIGHT, 28.349523125 },
    /* temperature handled by to/from kelvin functions */
    { "c",  DIM_TEMP,   0.0 },
    { "f",  DIM_TEMP,   0.0 },
    { "k",  DIM_TEMP,   0.0 },
};
static const size_t N_UNITS = sizeof(UNITS) / sizeof(UNITS[0]);

/* Find a unit by case-insensitive name. Returns NULL on miss. */
static const unit_t *find_unit(const char *name)
{
    for (size_t i = 0; i < N_UNITS; i++) {
        if (strcasecmp(UNITS[i].name, name) == 0) return &UNITS[i];
    }
    return NULL;
}

/* Parse a floating-point CLI argument. Returns 0 on success, -1 on failure
 * (and writes a human-friendly reason to stderr). */
static int parse_double(const char *s, double *out)
{
    if (s == NULL || *s == '\0') {
        fputs("error: empty number\n", stderr);
        return -1;
    }
    errno = 0;
    char *end = NULL;
    double v = strtod(s, &end);

    if (end == s) {
        fprintf(stderr, "error: not a number: '%s'\n", s);
        return -1;
    }
    /* allow trailing whitespace, nothing else */
    while (*end != '\0' && isspace((unsigned char)*end)) end++;
    if (*end != '\0') {
        fprintf(stderr, "error: trailing junk after number: '%s'\n", end);
        return -1;
    }
    if (errno == ERANGE) {
        if (v == HUGE_VAL || v == -HUGE_VAL) {
            fprintf(stderr, "error: number overflows double: '%s'\n", s);
            return -1;
        }
        /* underflow to a subnormal/zero — usually fine for conversion, but
         * warn anyway because it's almost always a mistake. */
        fprintf(stderr, "error: number underflows to zero: '%s'\n", s);
        return -1;
    }
    if (isnan(v) || isinf(v)) {
        fputs("error: NaN/Inf not accepted\n", stderr);
        return -1;
    }
    *out = v;
    return 0;
}

static double temp_to_kelvin(const char *unit, double v)
{
    if (strcasecmp(unit, "c") == 0) return v + 273.15;
    if (strcasecmp(unit, "f") == 0) return (v - 32.0) * 5.0 / 9.0 + 273.15;
    return v;  /* "k" */
}

static double temp_from_kelvin(const char *unit, double k)
{
    if (strcasecmp(unit, "c") == 0) return k - 273.15;
    if (strcasecmp(unit, "f") == 0) return (k - 273.15) * 9.0 / 5.0 + 32.0;
    return k;
}

static void print_list(void)
{
    printf("length:  ");
    int first = 1;
    for (size_t i = 0; i < N_UNITS; i++) if (UNITS[i].dim == DIM_LENGTH) {
        printf("%s%s", first ? "" : ", ", UNITS[i].name); first = 0;
    }
    printf("\nweight:  "); first = 1;
    for (size_t i = 0; i < N_UNITS; i++) if (UNITS[i].dim == DIM_WEIGHT) {
        printf("%s%s", first ? "" : ", ", UNITS[i].name); first = 0;
    }
    printf("\ntemp:    "); first = 1;
    for (size_t i = 0; i < N_UNITS; i++) if (UNITS[i].dim == DIM_TEMP) {
        printf("%s%s", first ? "" : ", ", UNITS[i].name); first = 0;
    }
    putchar('\n');
}

static void usage(FILE *f)
{
    fputs(
        "usage: convert <value> <from-unit> <to-unit>\n"
        "       convert --list\n"
        "       convert --help\n",
        f);
}

int main(int argc, char **argv)
{
    if (argc == 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        usage(stdout);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        print_list();
        return 0;
    }
    if (argc != 4) {
        usage(stderr);
        return 1;
    }

    double value;
    if (parse_double(argv[1], &value) < 0) return 2;

    const unit_t *from = find_unit(argv[2]);
    const unit_t *to   = find_unit(argv[3]);
    if (from == NULL) { fprintf(stderr, "error: unknown unit: '%s'\n", argv[2]); return 2; }
    if (to   == NULL) { fprintf(stderr, "error: unknown unit: '%s'\n", argv[3]); return 2; }

    if (from->dim != to->dim) {
        static const char *names[DIM__N] = { "length", "weight", "temperature" };
        fprintf(stderr, "error: cannot convert %s to %s\n",
                names[from->dim], names[to->dim]);
        return 2;
    }

    double result;
    if (from->dim == DIM_TEMP) {
        double k = temp_to_kelvin(from->name, value);
        if (k < 0.0) {
            fprintf(stderr, "warning: result below absolute zero (%.4f K)\n", k);
        }
        result = temp_from_kelvin(to->name, k);
    } else {
        double in_si = value * from->factor;
        result = in_si / to->factor;
    }

    /* Format: temperatures get the degree sign for c/f, weight/length stay plain. */
    if (from->dim == DIM_TEMP) {
        const char *fsuf = (from->name[0] == 'k') ? "K" : (from->name[0] == 'c') ? "°C" : "°F";
        const char *tsuf = (to->name[0]   == 'k') ? "K" : (to->name[0]   == 'c') ? "°C" : "°F";
        printf("%.4f %s = %.4f %s\n", value, fsuf, result, tsuf);
    } else {
        printf("%.4f %s = %.4f %s\n", value, from->name, result, to->name);
    }
    return 0;
}
