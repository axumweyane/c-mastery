# Lecture 10 — Notes

## Tagged unions in C

A "tagged union" is the C/C++ name for what other languages call **sum
types** or **algebraic data types**:

```c
typedef enum { EV_CREATE, EV_DEPOSIT, EV_WITHDRAW, EV_TRANSFER } ev_kind_t;

typedef struct {
    ev_kind_t kind;
    time_t    ts;
    char      acct[32];
    char      acct2[32];   /* only valid when kind == EV_TRANSFER */
    long      cents;
    uint64_t  prev_hash;
    uint64_t  hash;
} event_t;
```

We could have used an actual `union`:

```c
struct event {
    ev_kind_t kind;
    time_t    ts;
    char      acct[32];
    long      cents;
    union {
        struct { char to[32]; } transfer;
        /* others: no extra fields */
    } u;
};
```

The "flat with extras" approach is simpler and the wasted bytes per event
(32 B for `acct2`) are negligible. The lesson is the discriminator
pattern: **always read `kind` first, then access only the matching fields**.

## Discriminator discipline

If you read `e->acct2` when `e->kind` isn't `EV_TRANSFER`, you might be
reading "valid" zeros, garbage, or stale data depending on how the event
was created. **Treat it as undefined unless your tag says you can.**

GCC won't help you with this. Languages like Rust and ML have non-erasable
tags and refuse to compile code that accesses the wrong arm.

## How the hash chain works

For event #n we store:
- `prev_hash` = the `hash` of event #(n-1)  (or 0 for the first event)
- `hash` = FNV-1a of (prev_hash || all the fields of event #n)

To tamper with event #k undetectably you'd need to:
1. Modify event #k's content.
2. Recompute event #k's hash so it still matches.
3. Update event #(k+1)'s `prev_hash`.
4. Recompute event #(k+1)'s hash.
5. ... cascade all the way to the end.

You'd need to rewrite every subsequent event. If the audit-log is
**append-only with a trusted last-line snapshot** (or a periodically
notarised hash signed by a third party), even rewriting everything won't
help — the latest hash won't match what was published.

This is **exactly** what git's commit hashes do (using SHA-1, now
transitioning to SHA-256). The chain is the integrity guarantee.

## FNV-1a is fine for this lecture, NOT for production

FNV-1a is a *non-cryptographic* hash. It detects accidental tampering and
random bit-flips, but a determined attacker can find collisions. For real
audit logs use **SHA-256** (via OpenSSL's `EVP_DigestUpdate`, or
`libsodium`'s `crypto_generichash`).

Why use FNV here? Tiny, dependency-free, fast — the lecture is about the
*pattern*, not the cryptographic strength.

## Why parsing was hard

The first version used `strtok_r` to split lines. That broke on
non-transfer events because `acct2` was empty, producing `"||"` in the
serialised line — and `strtok_r` collapses consecutive delimiters.

The fix is a hand-rolled splitter that **respects empty fields**:

```c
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
```

If you want a token between every delimiter (including empties), don't
use `strtok` — its API is wrong for that. CSV, TSV, anything with empty
columns has the same pitfall.

## Money in cents

We store amounts as `long` cents, not `double`. **Never use floating
point for currency** — `0.1 + 0.2 != 0.3` and after a few thousand
transactions you've drifted. Round once at the boundary (parse_amount),
do all the math in cents, and only convert to a decimal for display.

This is what databases (`NUMERIC`, `DECIMAL`) and banking APIs use
internally.
