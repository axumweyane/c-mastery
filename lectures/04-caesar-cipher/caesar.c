/*
 * caesar.c — Caesar cipher with shift k.
 *
 *   caesar -e -k 3            encrypt stdin
 *   caesar -d -k 3 file.txt   decrypt a file
 *   echo hi | caesar -e -k 0  (identity)
 *
 * Why a separate program from "rot13"? Because it parameterises the shift.
 * rot13 is just `caesar -e -k 13` and is its own inverse.
 *
 * Why `unsigned char`? Because the C standard says `char` may be signed,
 * and indexing tables / doing arithmetic on negative chars is UB. ALWAYS
 * cast to `unsigned char` before passing to `<ctype.h>` functions.
 */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Apply Caesar shift to a single character. Returns the (possibly shifted)
 * character. Non-letters pass through unchanged. */
static int caesar_byte(int c, int k)
{
    /* Normalise k into [0,25] — supports negative shifts and "unrolled" keys. */
    int m = k % 26;
    if (m < 0) m += 26;
    if (c >= 'a' && c <= 'z') return 'a' + (c - 'a' + m) % 26;
    if (c >= 'A' && c <= 'Z') return 'A' + (c - 'A' + m) % 26;
    return c;
}

/* Encrypt or decrypt a whole FILE *in to FILE *out. */
static int caesar_stream(FILE *in, FILE *out, int k)
{
    int c;
    while ((c = fgetc(in)) != EOF) {
        if (fputc(caesar_byte(c, k), out) == EOF) {
            perror("write");
            return -1;
        }
    }
    if (ferror(in)) { perror("read"); return -1; }
    return 0;
}

static void usage(FILE *f)
{
    fputs(
        "usage: caesar -e|-d -k <0..25> [file]\n"
        "  -e  encrypt\n"
        "  -d  decrypt\n"
        "  -k  shift (integer; -d is equivalent to -e with 26-k)\n"
        "  file: read from instead of stdin\n",
        f);
}

int main(int argc, char **argv)
{
    int mode_enc = -1;  /* 1 = encrypt, 0 = decrypt */
    int k = 0;
    int have_k = 0;
    const char *path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-e") == 0)      mode_enc = 1;
        else if (strcmp(argv[i], "-d") == 0) mode_enc = 0;
        else if (strcmp(argv[i], "-k") == 0) {
            if (i + 1 >= argc) { usage(stderr); return 1; }
            errno = 0;
            char *end = NULL;
            long v = strtol(argv[++i], &end, 10);
            if (end == argv[i] || *end != '\0' || errno != 0) {
                fprintf(stderr, "bad -k value: '%s'\n", argv[i]);
                return 1;
            }
            if (v < -1000000 || v > 1000000) {
                fputs("k out of range\n", stderr); return 1;
            }
            k = (int)v;
            have_k = 1;
        }
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(stdout); return 0;
        }
        else if (argv[i][0] == '-') {
            fprintf(stderr, "unknown flag '%s'\n", argv[i]); usage(stderr); return 1;
        }
        else if (path == NULL) {
            path = argv[i];
        }
        else {
            usage(stderr); return 1;
        }
    }

    if (mode_enc == -1 || !have_k) {
        usage(stderr); return 1;
    }

    int effective = mode_enc ? k : (26 - (k % 26 + 26) % 26);

    FILE *in = stdin;
    if (path) {
        in = fopen(path, "rb");
        if (!in) { perror(path); return 1; }
    }

    int rc = caesar_stream(in, stdout, effective);

    if (in != stdin) fclose(in);
    return (rc == 0) ? 0 : 2;
}
