/*
 * bank.c — toy bank-account CLI with a tamper-evident append-only log.
 *
 * Subcommands:
 *   bank create   <acct> <amount>
 *   bank deposit  <acct> <amount>
 *   bank withdraw <acct> <amount>
 *   bank transfer <from> <to> <amount>
 *   bank balance  <acct>
 *   bank log
 *   bank verify
 *
 * Persistence: a single append-only file in the cwd named bank.log.
 * Override via env BANK_LOG=/path/to/log.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- tagged union: event kinds ---- */

typedef enum {
    EV_CREATE,
    EV_DEPOSIT,
    EV_WITHDRAW,
    EV_TRANSFER
} ev_kind_t;

typedef struct {
    ev_kind_t kind;
    time_t    ts;
    char      acct[32];
    char      acct2[32];   /* only for EV_TRANSFER */
    long      cents;       /* amount in cents */
    uint64_t  prev_hash;
    uint64_t  hash;
} event_t;

static const char *kind_name(ev_kind_t k)
{
    switch (k) {
        case EV_CREATE:   return "CREATE";
        case EV_DEPOSIT:  return "DEPOSIT";
        case EV_WITHDRAW: return "WITHDRAW";
        case EV_TRANSFER: return "TRANSFER";
    }
    return "?";
}

static int kind_parse(const char *s, ev_kind_t *out)
{
    if (strcmp(s, "CREATE")   == 0) { *out = EV_CREATE;   return 0; }
    if (strcmp(s, "DEPOSIT")  == 0) { *out = EV_DEPOSIT;  return 0; }
    if (strcmp(s, "WITHDRAW") == 0) { *out = EV_WITHDRAW; return 0; }
    if (strcmp(s, "TRANSFER") == 0) { *out = EV_TRANSFER; return 0; }
    return -1;
}

/* ---- FNV-1a 64-bit ---- */

static uint64_t fnv1a64_init(void) { return 0xcbf29ce484222325ULL; }
static uint64_t fnv1a64_update(uint64_t h, const void *buf, size_t n)
{
    const unsigned char *p = buf;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x100000001b3ULL; }
    return h;
}
static uint64_t fnv1a64_str(uint64_t h, const char *s)
{
    return fnv1a64_update(h, s, strlen(s));
}

/* Hash of an event = hash(prev_hash || kind || ts || acct || acct2 || cents) */
static uint64_t event_hash(const event_t *e)
{
    uint64_t h = fnv1a64_init();
    h = fnv1a64_update(h, &e->prev_hash, sizeof e->prev_hash);
    int k = (int)e->kind;
    h = fnv1a64_update(h, &k, sizeof k);
    h = fnv1a64_update(h, &e->ts, sizeof e->ts);
    h = fnv1a64_str(h, e->acct);
    h = fnv1a64_str(h, e->acct2);
    h = fnv1a64_update(h, &e->cents, sizeof e->cents);
    return h;
}

/* ---- amount parsing ---- */

static int parse_amount(const char *s, long *cents)
{
    /* accepts "123", "123.45", ".5" -- non-negative */
    if (!s || !*s) return -1;
    char *end = NULL;
    errno = 0;
    double v = strtod(s, &end);
    if (end == s || errno != 0 || v < 0 || v > 1e12) return -1;
    /* skip trailing whitespace */
    while (*end && isspace((unsigned char)*end)) end++;
    if (*end != '\0') return -1;
    /* round to cents */
    *cents = (long)(v * 100.0 + 0.5);
    return 0;
}

/* ---- log file I/O ---- */

static const char *log_path(void)
{
    const char *p = getenv("BANK_LOG");
    return p ? p : "bank.log";
}

/* Append one event. Computes hash. Returns 0 on success. */
static int log_append(const event_t *in)
{
    event_t e = *in;
    /* find prev hash by reading the file's last line */
    e.prev_hash = 0;
    FILE *r = fopen(log_path(), "rb");
    if (r) {
        char line[1024];
        char last[1024] = {0};
        while (fgets(line, sizeof line, r)) {
            if (strlen(line) > 1) memcpy(last, line, sizeof last);
        }
        fclose(r);
        if (last[0]) {
            /* parse last hash field */
            char *p = strrchr(last, '|');
            if (p) {
                e.prev_hash = strtoull(p + 1, NULL, 16);
            }
        }
    }
    e.hash = event_hash(&e);

    FILE *f = fopen(log_path(), "ab");
    if (!f) { perror(log_path()); return -1; }
    /* Format: TS|KIND|ACCT|ACCT2|CENTS|PREV|HASH\n */
    fprintf(f, "%lld|%s|%s|%s|%ld|%016" PRIx64 "|%016" PRIx64 "\n",
            (long long)e.ts, kind_name(e.kind), e.acct, e.acct2, e.cents,
            e.prev_hash, e.hash);
    fclose(f);
    return 0;
}

/* Parse a log line. Returns 0 on success.
 * We can't use strtok_r here because it collapses adjacent delimiters
 * (and acct2 is empty for non-transfer events, producing "||"). Manual
 * split preserves empty fields. */
static int parse_line(char *line, event_t *e)
{
    size_t L = strlen(line);
    while (L > 0 && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = '\0';
    if (L == 0) return -1;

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

/* Iterate the log, calling cb per event. State for the iterator is in *ud. */
typedef int (*event_cb)(const event_t *e, int idx, void *ud);

static int log_iter(event_cb cb, void *ud)
{
    FILE *f = fopen(log_path(), "rb");
    if (!f) return 0;  /* no log yet = empty */
    char line[2048];
    int idx = 0, rc = 0;
    while (fgets(line, sizeof line, f)) {
        event_t e;
        if (parse_line(line, &e) < 0) { rc = -1; break; }
        if ((rc = cb(&e, idx++, ud)) != 0) break;
    }
    fclose(f);
    return rc;
}

/* ---- balance computation ---- */

typedef struct {
    const char *target;
    long balance;
    int  found;
} bal_ud_t;

static int bal_cb(const event_t *e, int idx, void *ud)
{
    (void)idx;
    bal_ud_t *u = ud;
    int self  = (strcmp(e->acct,  u->target) == 0);
    int other = (e->kind == EV_TRANSFER && strcmp(e->acct2, u->target) == 0);
    if (!self && !other) return 0;
    u->found = 1;
    switch (e->kind) {
        case EV_CREATE:   if (self) u->balance += e->cents; break;
        case EV_DEPOSIT:  if (self) u->balance += e->cents; break;
        case EV_WITHDRAW: if (self) u->balance -= e->cents; break;
        case EV_TRANSFER:
            if (self)  u->balance -= e->cents;
            if (other) u->balance += e->cents;
            break;
    }
    return 0;
}

/* ---- subcommands ---- */

static int cmd_create(int argc, char **argv)
{
    if (argc != 4) { fputs("usage: bank create <acct> <amount>\n", stderr); return 1; }
    long c;
    if (parse_amount(argv[3], &c) < 0) { fputs("bad amount\n", stderr); return 2; }
    bal_ud_t u = { argv[2], 0, 0 };
    log_iter(bal_cb, &u);
    if (u.found) { fprintf(stderr, "account exists: %s\n", argv[2]); return 2; }
    event_t e = {0};
    e.kind = EV_CREATE; e.ts = time(NULL);
    snprintf(e.acct, sizeof e.acct, "%s", argv[2]);
    e.cents = c;
    return log_append(&e);
}

static int cmd_modify(int argc, char **argv, ev_kind_t kind)
{
    if (argc != 4) { fputs("usage: bank <op> <acct> <amount>\n", stderr); return 1; }
    long c;
    if (parse_amount(argv[3], &c) < 0) { fputs("bad amount\n", stderr); return 2; }
    bal_ud_t u = { argv[2], 0, 0 };
    log_iter(bal_cb, &u);
    if (!u.found) { fprintf(stderr, "no such account: %s\n", argv[2]); return 2; }
    if (kind == EV_WITHDRAW && u.balance < c) {
        fputs("insufficient funds\n", stderr); return 2;
    }
    event_t e = {0};
    e.kind = kind; e.ts = time(NULL);
    snprintf(e.acct, sizeof e.acct, "%s", argv[2]);
    e.cents = c;
    return log_append(&e);
}

static int cmd_transfer(int argc, char **argv)
{
    if (argc != 5) { fputs("usage: bank transfer <from> <to> <amount>\n", stderr); return 1; }
    long c;
    if (parse_amount(argv[4], &c) < 0) { fputs("bad amount\n", stderr); return 2; }
    bal_ud_t uf = { argv[2], 0, 0 };
    bal_ud_t ut = { argv[3], 0, 0 };
    log_iter(bal_cb, &uf);
    log_iter(bal_cb, &ut);
    if (!uf.found) { fprintf(stderr, "no such account: %s\n", argv[2]); return 2; }
    if (!ut.found) { fprintf(stderr, "no such account: %s\n", argv[3]); return 2; }
    if (uf.balance < c) { fputs("insufficient funds\n", stderr); return 2; }
    event_t e = {0};
    e.kind = EV_TRANSFER; e.ts = time(NULL);
    snprintf(e.acct,  sizeof e.acct,  "%s", argv[2]);
    snprintf(e.acct2, sizeof e.acct2, "%s", argv[3]);
    e.cents = c;
    return log_append(&e);
}

static int cmd_balance(int argc, char **argv)
{
    if (argc != 3) { fputs("usage: bank balance <acct>\n", stderr); return 1; }
    bal_ud_t u = { argv[2], 0, 0 };
    log_iter(bal_cb, &u);
    if (!u.found) { fprintf(stderr, "no such account: %s\n", argv[2]); return 2; }
    printf("%s: %.2f\n", argv[2], (double)u.balance / 100.0);
    return 0;
}

static int print_cb(const event_t *e, int idx, void *ud)
{
    (void)ud;
    struct tm tmv;
    gmtime_r(&e->ts, &tmv);
    char ts[32];
    strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tmv);
    if (e->kind == EV_TRANSFER)
        printf("#%d  %s  %-8s  %s -> %s  %.2f   hash=%016" PRIx64 " prev=%016" PRIx64 "\n",
               idx, ts, kind_name(e->kind), e->acct, e->acct2,
               (double)e->cents/100.0, e->hash, e->prev_hash);
    else
        printf("#%d  %s  %-8s  %s  %.2f   hash=%016" PRIx64 " prev=%016" PRIx64 "\n",
               idx, ts, kind_name(e->kind), e->acct,
               (double)e->cents/100.0, e->hash, e->prev_hash);
    return 0;
}

static int cmd_log(int argc, char **argv)
{
    (void)argc; (void)argv;
    return log_iter(print_cb, NULL);
}

typedef struct { uint64_t prev_hash; int bad_at; uint64_t bad_expected; uint64_t bad_got; int n; } verify_ud_t;

static int verify_cb(const event_t *e_in, int idx, void *ud)
{
    verify_ud_t *u = ud;
    event_t e = *e_in;
    /* Recompute. */
    if (e.prev_hash != u->prev_hash) {
        u->bad_at = idx; u->bad_expected = u->prev_hash; u->bad_got = e.prev_hash;
        return 1;
    }
    uint64_t recomp = event_hash(&e);
    if (recomp != e.hash) {
        u->bad_at = idx; u->bad_expected = recomp; u->bad_got = e.hash;
        return 1;
    }
    u->prev_hash = e.hash;
    u->n++;
    return 0;
}

static int cmd_verify(int argc, char **argv)
{
    (void)argc; (void)argv;
    verify_ud_t u = {0};
    int rc = log_iter(verify_cb, &u);
    if (rc < 0) { fputs("log parse error\n", stderr); return 2; }
    if (u.bad_at == 0 && rc == 0) {
        printf("audit-log integrity: OK (%d events)\n", u.n);
        return 0;
    }
    printf("audit-log integrity: BROKEN at event #%d (expected %016" PRIx64 " got %016" PRIx64 ")\n",
           u.bad_at, u.bad_expected, u.bad_got);
    return 4;
}

static void usage(FILE *f)
{
    fputs(
        "usage: bank <subcommand> [args]\n"
        "  create <acct> <amount>\n"
        "  deposit <acct> <amount>\n"
        "  withdraw <acct> <amount>\n"
        "  transfer <from> <to> <amount>\n"
        "  balance <acct>\n"
        "  log\n"
        "  verify\n",
        f);
}

int main(int argc, char **argv)
{
    if (argc < 2) { usage(stderr); return 1; }
    const char *sub = argv[1];
    if (strcmp(sub, "create")   == 0) return cmd_create(argc, argv);
    if (strcmp(sub, "deposit")  == 0) return cmd_modify(argc, argv, EV_DEPOSIT);
    if (strcmp(sub, "withdraw") == 0) return cmd_modify(argc, argv, EV_WITHDRAW);
    if (strcmp(sub, "transfer") == 0) return cmd_transfer(argc, argv);
    if (strcmp(sub, "balance")  == 0) return cmd_balance(argc, argv);
    if (strcmp(sub, "log")      == 0) return cmd_log(argc, argv);
    if (strcmp(sub, "verify")   == 0) return cmd_verify(argc, argv);
    usage(stderr);
    return 1;
}
