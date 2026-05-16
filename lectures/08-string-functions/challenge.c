/*
 * challenge.c — UTF-8 code-point counter and (best-effort) grapheme counter.
 *
 * UTF-8 encoding refresher:
 *
 *   1 byte:  0xxxxxxx                              U+0000..U+007F
 *   2 byte:  110xxxxx 10xxxxxx                     U+0080..U+07FF
 *   3 byte:  1110xxxx 10xxxxxx 10xxxxxx            U+0800..U+FFFF
 *   4 byte:  11110xxx 10xxxxxx 10xxxxxx 10xxxxxx   U+10000..U+10FFFF
 *
 * Self-synchronising property: a continuation byte starts with `10`. The
 * lead byte starts with `0`, `110`, `1110`, or `11110`. To count code
 * points, we just count NON-continuation bytes.
 *
 * The grapheme counter is a heuristic — proper grapheme clustering needs
 * Unicode tables (ICU / utf8proc). We do a much simpler thing: treat
 * common combining-mark blocks as zero-width to give a sensible
 * approximation. Documented as "approximate".
 *
 * Usage:
 *   ./utf8_count                    # stdin
 *   ./utf8_count file.txt
 *   ./utf8_count --check 'abc'      # check a literal string
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Returns 1 if c is a UTF-8 continuation byte (10xxxxxx). */
static int is_cont(unsigned char c) { return (c & 0xC0u) == 0x80u; }

/* Returns the number of bytes the UTF-8 sequence starting at `lead` should
 * have, or 0 if `lead` is itself a continuation byte (invalid here).
 * Returns -1 if the lead is illegal (e.g. 0xC0, 0xC1, 0xF5+). */
static int utf8_seq_len(unsigned char lead)
{
    if ((lead & 0x80u) == 0)        return 1;
    if ((lead & 0xE0u) == 0xC0u)    return 2;
    if ((lead & 0xF0u) == 0xE0u)    return 3;
    if ((lead & 0xF8u) == 0xF0u)    return 4;
    return -1;
}

/* Decode one UTF-8 codepoint starting at p (with len bytes available).
 * Returns the codepoint or -1 on encoding error. *consumed is set to
 * how many bytes were consumed (or 1 on error, to skip past). */
static int32_t utf8_decode(const unsigned char *p, size_t len, size_t *consumed)
{
    if (len == 0) { *consumed = 0; return -1; }
    int sl = utf8_seq_len(p[0]);
    if (sl <= 0 || (size_t)sl > len) { *consumed = 1; return -1; }
    int32_t cp;
    switch (sl) {
        case 1: cp = p[0]; break;
        case 2:
            if (!is_cont(p[1])) { *consumed = 1; return -1; }
            cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
            if (cp < 0x80) { *consumed = (size_t)sl; return -1; }  /* overlong */
            break;
        case 3:
            if (!is_cont(p[1]) || !is_cont(p[2])) { *consumed = 1; return -1; }
            cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            if (cp < 0x800) { *consumed = (size_t)sl; return -1; }
            if (cp >= 0xD800 && cp <= 0xDFFF) { *consumed = (size_t)sl; return -1; }  /* surrogate */
            break;
        case 4:
            if (!is_cont(p[1]) || !is_cont(p[2]) || !is_cont(p[3])) { *consumed = 1; return -1; }
            cp = ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12)
               | ((p[2] & 0x3F) << 6)  | (p[3] & 0x3F);
            if (cp < 0x10000 || cp > 0x10FFFF) { *consumed = (size_t)sl; return -1; }
            break;
        default: *consumed = 1; return -1;
    }
    *consumed = (size_t)sl;
    return cp;
}

/* Combining-mark detector (very approximate — just the most-used ranges):
 *  - U+0300..U+036F  Combining Diacritical Marks
 *  - U+1AB0..U+1AFF, U+1DC0..U+1DFF, U+20D0..U+20FF, U+FE20..U+FE2F
 *  - U+200D Zero-Width Joiner (joins emoji components into one grapheme)
 */
static int is_combining(int32_t cp)
{
    if (cp >= 0x0300 && cp <= 0x036F) return 1;
    if (cp >= 0x1AB0 && cp <= 0x1AFF) return 1;
    if (cp >= 0x1DC0 && cp <= 0x1DFF) return 1;
    if (cp >= 0x20D0 && cp <= 0x20FF) return 1;
    if (cp >= 0xFE20 && cp <= 0xFE2F) return 1;
    if (cp == 0x200D) return 1;
    return 0;
}

typedef struct {
    long bytes;
    long codepoints;
    long graphemes;     /* approximate */
    long invalid;
} utf8_stats_t;

static utf8_stats_t count(const unsigned char *p, size_t n)
{
    utf8_stats_t s = {0};
    s.bytes = (long)n;
    int prev_was_grapheme = 0;
    while (n > 0) {
        size_t c = 0;
        int32_t cp = utf8_decode(p, n, &c);
        if (cp < 0) {
            s.invalid++;
            p += c; n -= c;
            continue;
        }
        s.codepoints++;
        if (!is_combining(cp)) { s.graphemes++; prev_was_grapheme = 1; }
        else if (!prev_was_grapheme) { s.graphemes++; }  /* combining at start */
        p += c; n -= c;
    }
    return s;
}

/* Print one report. */
static void report(const utf8_stats_t *s)
{
    printf("bytes:       %ld\n", s->bytes);
    printf("codepoints:  %ld\n", s->codepoints);
    printf("graphemes:   %ld  (approximate)\n", s->graphemes);
    if (s->invalid) printf("invalid:     %ld\n", s->invalid);
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--check") == 0) {
        size_t L = strlen(argv[2]);
        utf8_stats_t s = count((const unsigned char *)argv[2], L);
        report(&s);
        return s.invalid > 0 ? 3 : 0;
    }

    FILE *in = stdin;
    if (argc == 2) {
        in = fopen(argv[1], "rb");
        if (!in) { perror(argv[1]); return 1; }
    } else if (argc > 2) {
        fputs("usage: utf8_count [file] | --check <string>\n", stderr);
        return 1;
    }

    /* slurp */
    size_t cap = 4096, len = 0;
    unsigned char *buf = malloc(cap);
    if (!buf) { if (in != stdin) fclose(in); return 2; }
    int c;
    while ((c = fgetc(in)) != EOF) {
        if (len + 1 >= cap) {
            size_t nc = cap * 2;
            unsigned char *nb = realloc(buf, nc);
            if (!nb) { free(buf); if (in!=stdin) fclose(in); return 2; }
            buf = nb; cap = nc;
        }
        buf[len++] = (unsigned char)c;
    }
    if (in != stdin) fclose(in);

    utf8_stats_t s = count(buf, len);
    report(&s);
    free(buf);
    return s.invalid > 0 ? 3 : 0;
}
