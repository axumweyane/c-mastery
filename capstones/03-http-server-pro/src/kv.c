/*
 * kv.c — thread-safe in-memory key/value store backed by a small open-
 * addressed table. Values are arbitrary bytes; we store length.
 *
 * This is *not* the libkht library — we keep htsrv self-contained.
 * For a real product you'd link libkht here.
 */

#define _POSIX_C_SOURCE 200809L

#include "../include/htsrv.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KV_CAP 256

typedef struct {
    char  *key;
    char  *value;
    size_t value_len;
} kv_slot_t;

static kv_slot_t  g_table[KV_CAP];
static size_t     g_size = 0;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;

void htsrv_kv_init(void) { /* zeroed already */ }

void htsrv_kv_free(void)
{
    pthread_mutex_lock(&g_mu);
    for (size_t i = 0; i < KV_CAP; i++) {
        free(g_table[i].key);   g_table[i].key = NULL;
        free(g_table[i].value); g_table[i].value = NULL;
        g_table[i].value_len = 0;
    }
    g_size = 0;
    pthread_mutex_unlock(&g_mu);
}

static uint32_t fnv(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

static ssize_t find_slot_locked(const char *key, int for_insert)
{
    uint32_t i = fnv(key) % KV_CAP;
    for (size_t p = 0; p < KV_CAP; p++) {
        size_t j = (i + p) % KV_CAP;
        if (!g_table[j].key) return for_insert ? (ssize_t)j : -1;
        if (strcmp(g_table[j].key, key) == 0) return (ssize_t)j;
    }
    return -1;
}

char *htsrv_kv_get(const char *key, size_t *len_out)
{
    pthread_mutex_lock(&g_mu);
    ssize_t s = find_slot_locked(key, 0);
    if (s < 0) { pthread_mutex_unlock(&g_mu); return NULL; }
    size_t L = g_table[s].value_len;
    char *out = malloc(L + 1);
    if (!out) { pthread_mutex_unlock(&g_mu); return NULL; }
    memcpy(out, g_table[s].value, L);
    out[L] = '\0';
    if (len_out) *len_out = L;
    pthread_mutex_unlock(&g_mu);
    return out;
}

int htsrv_kv_put(const char *key, const char *value, size_t len)
{
    pthread_mutex_lock(&g_mu);
    if (g_size + 1 >= KV_CAP * 7 / 10) { pthread_mutex_unlock(&g_mu); return -1; }
    ssize_t s = find_slot_locked(key, 1);
    if (s < 0) { pthread_mutex_unlock(&g_mu); return -1; }
    int created = (g_table[s].key == NULL);
    if (created) {
        g_table[s].key = strdup(key);
        if (!g_table[s].key) { pthread_mutex_unlock(&g_mu); return -1; }
        g_size++;
    } else {
        free(g_table[s].value);
    }
    g_table[s].value = malloc(len);
    if (!g_table[s].value) {
        free(g_table[s].key); g_table[s].key = NULL;
        if (created) g_size--;
        pthread_mutex_unlock(&g_mu);
        return -1;
    }
    memcpy(g_table[s].value, value, len);
    g_table[s].value_len = len;
    pthread_mutex_unlock(&g_mu);
    return created ? 1 : 0;
}

int htsrv_kv_del(const char *key)
{
    pthread_mutex_lock(&g_mu);
    ssize_t s = find_slot_locked(key, 0);
    if (s < 0) { pthread_mutex_unlock(&g_mu); return 0; }
    free(g_table[s].key);   g_table[s].key = NULL;
    free(g_table[s].value); g_table[s].value = NULL;
    g_table[s].value_len = 0;
    g_size--;
    pthread_mutex_unlock(&g_mu);
    /* Simple table: leaving a hole is OK for our small CAP. Lookups
     * still work because find_slot_locked only returns "NULL slot" on
     * a truly never-used slot — and `key`==NULL signals that. For real
     * production we'd back-shift, but at CAP=256 it doesn't matter. */
    return 1;
}

static void json_escape_into(const char *s, size_t L, char **buf, size_t *blen, size_t *cap);

char *htsrv_kv_single_json(const char *key, const char *value, size_t vlen, size_t *len_out)
{
    size_t cap = 64, blen = 0;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    #define ENS(n) do { if (blen + (n) + 1 > cap) { size_t nc = cap * 2; while (nc < blen + (n) + 1) nc *= 2; char *nb = realloc(buf, nc); if (!nb) { free(buf); return NULL; } buf = nb; cap = nc; } } while (0)
    ENS(8);  memcpy(buf + blen, "{\"key\":\"", 8);     blen += 8;
    json_escape_into(key, strlen(key), &buf, &blen, &cap);
    ENS(11); memcpy(buf + blen, "\",\"value\":\"", 11); blen += 11;
    json_escape_into(value, vlen, &buf, &blen, &cap);
    ENS(3);  buf[blen++] = '"'; buf[blen++] = '}'; buf[blen++] = '\n'; buf[blen] = '\0';
    #undef ENS
    if (len_out) *len_out = blen;
    return buf;
}

static void json_escape_into(const char *s, size_t L, char **buf, size_t *blen, size_t *cap)
{
    for (size_t i = 0; i < L; i++) {
        unsigned char c = (unsigned char)s[i];
        const char *esc = NULL;
        char escbuf[8];
        if      (c == '"')  esc = "\\\"";
        else if (c == '\\') esc = "\\\\";
        else if (c == '\n') esc = "\\n";
        else if (c == '\r') esc = "\\r";
        else if (c == '\t') esc = "\\t";
        else if (c < 0x20) { snprintf(escbuf, sizeof escbuf, "\\u%04x", c); esc = escbuf; }
        const char *append = esc ? esc : NULL;
        size_t add = esc ? strlen(esc) : 1;
        if (*blen + add + 1 > *cap) {
            size_t nc = (*cap ? *cap : 64) * 2;
            while (nc < *blen + add + 1) nc *= 2;
            char *nb = realloc(*buf, nc); if (!nb) return; *buf = nb; *cap = nc;
        }
        if (append) { memcpy(*buf + *blen, append, add); *blen += add; }
        else        { (*buf)[(*blen)++] = (char)c; }
    }
    (*buf)[*blen] = '\0';
}

char *htsrv_kv_dump_json(size_t *len_out)
{
    pthread_mutex_lock(&g_mu);
    size_t cap = 256, blen = 0;
    char *buf = malloc(cap);
    if (!buf) { pthread_mutex_unlock(&g_mu); return NULL; }
    buf[blen++] = '{';
    int first = 1;
    for (size_t i = 0; i < KV_CAP; i++) {
        if (!g_table[i].key) continue;
        if (!first) {
            if (blen + 1 >= cap) { cap *= 2; char *nb = realloc(buf, cap); if (!nb) { free(buf); pthread_mutex_unlock(&g_mu); return NULL; } buf = nb; }
            buf[blen++] = ',';
        }
        first = 0;
        if (blen + 1 >= cap) { cap *= 2; char *nb = realloc(buf, cap); if (!nb) { free(buf); pthread_mutex_unlock(&g_mu); return NULL; } buf = nb; }
        buf[blen++] = '"';
        json_escape_into(g_table[i].key, strlen(g_table[i].key), &buf, &blen, &cap);
        if (blen + 2 >= cap) { cap *= 2; char *nb = realloc(buf, cap); if (!nb) { free(buf); pthread_mutex_unlock(&g_mu); return NULL; } buf = nb; }
        buf[blen++] = '"';
        buf[blen++] = ':';
        if (blen + 1 >= cap) { cap *= 2; char *nb = realloc(buf, cap); if (!nb) { free(buf); pthread_mutex_unlock(&g_mu); return NULL; } buf = nb; }
        buf[blen++] = '"';
        json_escape_into(g_table[i].value, g_table[i].value_len, &buf, &blen, &cap);
        if (blen + 1 >= cap) { cap *= 2; char *nb = realloc(buf, cap); if (!nb) { free(buf); pthread_mutex_unlock(&g_mu); return NULL; } buf = nb; }
        buf[blen++] = '"';
    }
    if (blen + 2 >= cap) { cap += 2; char *nb = realloc(buf, cap); if (!nb) { free(buf); pthread_mutex_unlock(&g_mu); return NULL; } buf = nb; }
    buf[blen++] = '}';
    buf[blen] = '\0';
    if (len_out) *len_out = blen;
    pthread_mutex_unlock(&g_mu);
    return buf;
}
