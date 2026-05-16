/*
 * challenge.c — break a Caesar cipher without the key.
 *
 * Method: try all 26 shifts, score each candidate plaintext by chi-squared
 * distance to the English letter frequency distribution, and pick the best.
 *
 *   chi^2 = sum over letters l of: (observed[l] - expected[l])^2 / expected[l]
 *
 * Lower is better. The CORRECT shift will (almost always) score lowest,
 * because non-English permutations have lopsided distributions.
 *
 * Reads ciphertext from stdin or argv[1] (filename).
 * Prints:
 *   stderr: "best key: K  (chi^2 = X)"
 *   stdout: the decrypted plaintext
 */

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Standard English letter frequencies (percent), a..z.
 * Source: Beker & Piper, Cipher Systems (1982). */
static const double ENG_FREQ[26] = {
    8.167, 1.492, 2.782, 4.253, 12.702, 2.228, 2.015, 6.094, 6.966, 0.153,
    0.772, 4.025, 2.406, 6.749, 7.507, 1.929, 0.095, 5.987, 6.327, 9.056,
    2.758, 0.978, 2.360, 0.150, 1.974, 0.074
};

/* Slurp all input. Caller frees. Sets *len. Returns NULL on OOM/EOF. */
static char *slurp(FILE *in, size_t *len_out)
{
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    int c;
    while ((c = fgetc(in)) != EOF) {
        if (len + 1 >= cap) {
            size_t ncap = cap * 2;
            char *nb = realloc(buf, ncap);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
            cap = ncap;
        }
        buf[len++] = (char)c;
    }
    buf[len] = '\0';
    *len_out = len;
    return buf;
}

static int caesar_byte(int c, int k)
{
    int m = ((k % 26) + 26) % 26;
    if (c >= 'a' && c <= 'z') return 'a' + (c - 'a' + m) % 26;
    if (c >= 'A' && c <= 'Z') return 'A' + (c - 'A' + m) % 26;
    return c;
}

/* Count letter freq (a..z, case-folded). Returns total letter count. */
static long count_letters(const char *s, size_t len, long count[26])
{
    long total = 0;
    for (size_t i = 0; i < 26; i++) count[i] = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        if (c >= 'a' && c <= 'z') {
            count[c - 'a']++;
            total++;
        }
    }
    return total;
}

static double chi_squared(const long count[26], long total)
{
    if (total == 0) return INFINITY;
    double t = (double)total;
    double chi = 0.0;
    for (int i = 0; i < 26; i++) {
        double observed = (double)count[i];
        double expected = ENG_FREQ[i] * t / 100.0;
        double diff = observed - expected;
        chi += (diff * diff) / expected;
    }
    return chi;
}

int main(int argc, char **argv)
{
    FILE *in = stdin;
    if (argc == 2) {
        in = fopen(argv[1], "rb");
        if (!in) { perror(argv[1]); return 1; }
    } else if (argc > 2) {
        fputs("usage: caesar_break [file]\n", stderr);
        return 1;
    }

    size_t len = 0;
    char *cipher = slurp(in, &len);
    if (in != stdin) fclose(in);
    if (!cipher) { fputs("input failed\n", stderr); return 2; }

    if (len == 0) {
        fputs("empty input\n", stderr);
        free(cipher);
        return 2;
    }

    int best_k    = 0;
    double best_x = INFINITY;
    long   count[26];

    /* Try every possible decryption shift. For ciphertext encrypted with key k,
     * the correct decryption shift is 26 - k. We try all 26 to be safe. */
    char *trial = malloc(len + 1);
    if (!trial) { free(cipher); return 2; }

    for (int shift = 0; shift < 26; shift++) {
        for (size_t i = 0; i < len; i++) trial[i] = (char)caesar_byte(cipher[i], shift);
        trial[len] = '\0';
        long total = count_letters(trial, len, count);
        double x = chi_squared(count, total);
        if (x < best_x) { best_x = x; best_k = shift; }
    }

    /* Re-apply the winning shift and emit the plaintext on stdout. */
    for (size_t i = 0; i < len; i++) trial[i] = (char)caesar_byte(cipher[i], best_k);
    trial[len] = '\0';

    /* best_k is the decryption shift; the original encryption key was 26 - best_k mod 26. */
    int orig_key = (26 - best_k) % 26;
    fprintf(stderr, "best key: %d  (chi^2 = %.2f)\n", orig_key, best_x);
    fwrite(trial, 1, len, stdout);

    free(trial);
    free(cipher);
    return 0;
}
