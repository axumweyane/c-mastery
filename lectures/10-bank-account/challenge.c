/*
 * challenge.c — standalone audit-log verifier.
 *
 * Reads bank.log (or argv[1]), recomputes each event's hash, and exits
 * with status 0 if the chain is intact, 4 otherwise.
 *
 * This is the same chain logic as bank.c's `verify` subcommand, extracted
 * into a free-standing tool so a sysadmin / auditor can run it without
 * the bank binary. Keeps verification close to "trust no one".
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef enum { EV_CREATE, EV_DEPOSIT, EV_WITHDRAW, EV_TRANSFER } ev_kind_t;

typedef struct {
    ev_kind_t kind;
    time_t    ts;
    char      acct[32];
    char      acct2[32];
    long      cents;
    uint64_t  prev_hash;
    uint64_t  hash;
} event_t;

static int kind_parse(const char *s, ev_kind_t *out)
{
    if (strcmp(s, "CREATE")   == 0) { *out = EV_CREATE;   return 0; }
    if (strcmp(s, "DEPOSIT")  == 0) { *out = EV_DEPOSIT;  return 0; }
    if (strcmp(s, "WITHDRAW") == 0) { *out = EV_WITHDRAW; return 0; }
    if (strcmp(s, "TRANSFER") == 0) { *out = EV_TRANSFER; return 0; }
    return -1;
}

static uint64_t fnv_update(uint64_t h, const void *buf, size_t n)
{
    const unsigned char *p = buf;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x100000001b3ULL; }
    return h;
}
static uint64_t fnv_str(uint64_t h, const char *s) { return fnv_update(h, s, strlen(s)); }

static uint64_t event_hash(const event_t *e)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    h = fnv_update(h, &e->prev_hash, sizeof e->prev_hash);
    int k = (int)e->kind;
    h = fnv_update(h, &k, sizeof k);
    h = fnv_update(h, &e->ts, sizeof e->ts);
    h = fnv_str(h, e->acct);
    h = fnv_str(h, e->acct2);
    h = fnv_update(h, &e->cents, sizeof e->cents);
    return h;
}

static int parse_line(char *line, event_t *e)
{
    size_t L = strlen(line);
    while (L > 0 && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = '\0';
    if (L == 0) return -1;
    /* manual split preserves empty fields (acct2 is empty for non-transfers) */
    char *toks[7] = {0};
    int n = 0;
    char *start = line;
    for (char *p = line; ; p++) {
        if (*p == '|' || *p == '\0') {
            if (n >= 7) return -1;
            int last = (*p == '\0');
            *p = '\0';
            toks[n++] = start;
            if (last) break;
            start = p + 1;
        }
    }
    if (n != 7) return -1;
    memset(e, 0, sizeof *e);
    e->ts = (time_t)strtoll(toks[0], NULL, 10);
    if (kind_parse(toks[1], &e->kind) < 0) return -1;
    snprintf(e->acct,  sizeof e->acct,  "%s", toks[2]);
    snprintf(e->acct2, sizeof e->acct2, "%s", toks[3]);
    e->cents     = strtol(toks[4], NULL, 10);
    e->prev_hash = strtoull(toks[5], NULL, 16);
    e->hash      = strtoull(toks[6], NULL, 16);
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = (argc >= 2) ? argv[1] : "bank.log";
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (argc >= 2) { perror(path); return 1; }
        printf("audit-log integrity: OK (0 events) [no log file]\n");
        return 0;
    }
    char line[2048];
    uint64_t expected_prev = 0;
    int idx = 0, n = 0;
    while (fgets(line, sizeof line, f)) {
        event_t e;
        if (parse_line(line, &e) < 0) {
            fprintf(stderr, "parse error at line %d\n", idx + 1);
            fclose(f);
            return 5;
        }
        if (e.prev_hash != expected_prev) {
            printf("audit-log integrity: BROKEN at event #%d (prev expected %016" PRIx64 " got %016" PRIx64 ")\n",
                   idx, expected_prev, e.prev_hash);
            fclose(f); return 4;
        }
        uint64_t recomp = event_hash(&e);
        if (recomp != e.hash) {
            printf("audit-log integrity: BROKEN at event #%d (hash expected %016" PRIx64 " got %016" PRIx64 ")\n",
                   idx, recomp, e.hash);
            fclose(f); return 4;
        }
        expected_prev = e.hash;
        n++; idx++;
    }
    fclose(f);
    printf("audit-log integrity: OK (%d events)\n", n);
    return 0;
}
