/*
 * parser.c — tokenise a shell line, expand env vars & tildes, build the
 * pipeline structure.
 *
 * Grammar (informal):
 *   pipeline := command ('|' command)*
 *   command  := word (word | redir)*
 *   redir    := '<' word | '>' word | '>>' word | '2>' word
 *   word     := bareword | "quoted string" | 'single quoted'
 *
 * Quoting:
 *   '...' = literal, no expansion
 *   "..." = expands $VAR but not commands
 *
 * Comments: '#' to end of line, unless inside quotes.
 */

#define _POSIX_C_SOURCE 200809L

#include "../include/kirsh.h"

#include <ctype.h>
#include <errno.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Append a character to a dynamic buffer. */
static int buf_putc(char **buf, size_t *len, size_t *cap, char c)
{
    if (*len + 2 > *cap) {
        size_t nc = *cap ? *cap * 2 : 64;
        char *nb = realloc(*buf, nc);
        if (!nb) return -1;
        *buf = nb; *cap = nc;
    }
    (*buf)[(*len)++] = c;
    (*buf)[*len] = '\0';
    return 0;
}

/* Read [A-Za-z_][A-Za-z0-9_]* from *p, advance p, return alloc'd name. */
static char *read_ident(const char **p)
{
    const char *s = *p;
    if (!(isalpha((unsigned char)*s) || *s == '_')) return NULL;
    const char *q = s;
    while (isalnum((unsigned char)*q) || *q == '_') q++;
    size_t L = (size_t)(q - s);
    char *out = malloc(L + 1);
    if (!out) return NULL;
    memcpy(out, s, L);
    out[L] = '\0';
    *p = q;
    return out;
}

/* Expand a single $VAR or ${VAR} into out. Returns 0 on success. */
static int expand_var(const char **p, char **buf, size_t *len, size_t *cap)
{
    (*p)++; /* consume the $ */
    char *name = NULL;
    if (**p == '{') {
        (*p)++;
        const char *start = *p;
        while (**p && **p != '}') (*p)++;
        if (**p != '}') return -1;
        size_t L = (size_t)(*p - start);
        name = malloc(L + 1);
        if (!name) return -1;
        memcpy(name, start, L);
        name[L] = '\0';
        (*p)++;
    } else if (isalpha((unsigned char)**p) || **p == '_') {
        name = read_ident(p);
    } else if (**p == '?') {
        /* $? = last exit status — keep simple, no global state for now */
        (*p)++;
        return buf_putc(buf, len, cap, '0');
    } else {
        /* lone $: keep literal */
        return buf_putc(buf, len, cap, '$');
    }
    if (!name) return 0;
    const char *val = getenv(name);
    free(name);
    if (val) {
        while (*val) if (buf_putc(buf, len, cap, *val++) < 0) return -1;
    }
    return 0;
}

/* Expand ~ at start of word into $HOME or pw_dir. */
static int expand_tilde_at_start(const char *src, char **buf, size_t *len, size_t *cap)
{
    if (src[0] != '~') return 0;
    if (src[1] != '\0' && src[1] != '/') return 0;  /* ~name expansion: TODO */
    const char *home = getenv("HOME");
    if (!home) {
        struct passwd *pw = getpwuid(getuid());
        if (pw) home = pw->pw_dir;
    }
    if (!home) return 0;
    while (*home) if (buf_putc(buf, len, cap, *home++) < 0) return -1;
    return 1;
}

/* Read one word from *p (advancing). Handles quotes, $VAR, tilde, escapes.
 * Returns malloc'd string or NULL on error / EOF. *eof set if no word found. */
static char *read_word(const char **p, int *is_eof, char errbuf[128])
{
    *is_eof = 0;
    while (**p && isspace((unsigned char)**p)) (*p)++;
    if (**p == '\0' || **p == '#') { *is_eof = 1; return NULL; }
    if (**p == '|' || **p == '<' || **p == '>') {
        snprintf(errbuf, 128, "unexpected operator '%c' where word expected", **p);
        return NULL;
    }

    char *buf = NULL;
    size_t len = 0, cap = 0;
    int started = 0;

    /* tilde expansion only if leading and unquoted */
    if (**p == '~') {
        int n = expand_tilde_at_start(*p, &buf, &len, &cap);
        if (n < 0) { free(buf); return NULL; }
        if (n > 0) { (*p)++; started = 1; }
    }

    while (**p && !isspace((unsigned char)**p) && **p != '|' && **p != '<' && **p != '>' && **p != '#') {
        char c = **p;
        if (c == '\'') {
            (*p)++;
            while (**p && **p != '\'') {
                if (buf_putc(&buf, &len, &cap, **p) < 0) { free(buf); snprintf(errbuf, 128, "oom"); return NULL; }
                (*p)++;
                started = 1;
            }
            if (**p != '\'') { free(buf); snprintf(errbuf, 128, "unclosed '"); return NULL; }
            (*p)++;
            continue;
        }
        if (c == '"') {
            (*p)++;
            while (**p && **p != '"') {
                if (**p == '$') {
                    if (expand_var(p, &buf, &len, &cap) < 0) { free(buf); snprintf(errbuf, 128, "bad $..."); return NULL; }
                } else if (**p == '\\' && (*(*p + 1) == '"' || *(*p + 1) == '\\' || *(*p + 1) == '$')) {
                    (*p)++;
                    if (buf_putc(&buf, &len, &cap, **p) < 0) { free(buf); snprintf(errbuf, 128, "oom"); return NULL; }
                    (*p)++;
                } else {
                    if (buf_putc(&buf, &len, &cap, **p) < 0) { free(buf); snprintf(errbuf, 128, "oom"); return NULL; }
                    (*p)++;
                }
                started = 1;
            }
            if (**p != '"') { free(buf); snprintf(errbuf, 128, "unclosed \""); return NULL; }
            (*p)++;
            continue;
        }
        if (c == '\\' && (*p)[1]) {
            (*p)++;
            if (buf_putc(&buf, &len, &cap, **p) < 0) { free(buf); snprintf(errbuf, 128, "oom"); return NULL; }
            (*p)++;
            started = 1;
            continue;
        }
        if (c == '$') {
            if (expand_var(p, &buf, &len, &cap) < 0) { free(buf); snprintf(errbuf, 128, "bad $..."); return NULL; }
            started = 1;
            continue;
        }
        if (buf_putc(&buf, &len, &cap, c) < 0) { free(buf); snprintf(errbuf, 128, "oom"); return NULL; }
        (*p)++;
        started = 1;
    }

    if (!started) {
        free(buf);
        return NULL;
    }
    if (!buf) {
        /* expansion produced empty string; allocate a real "" */
        buf = strdup("");
    }
    return buf;
}

/* Try to consume a redirection operator at *p; if so, read its target word
 * and store into the appropriate field. Returns 1 if a redir was parsed,
 * 0 if no redir at *p, -1 on error. */
static int parse_redir(const char **p, kirsh_cmd_t *cmd, char errbuf[128])
{
    while (**p && isspace((unsigned char)**p)) (*p)++;
    if (**p == '<') {
        (*p)++;
        int is_eof = 0;
        char *w = read_word(p, &is_eof, errbuf);
        if (!w) { snprintf(errbuf, 128, "expected file after '<'"); return -1; }
        free(cmd->in_file);
        cmd->in_file = w;
        return 1;
    }
    if (**p == '>') {
        (*p)++;
        int append = 0;
        if (**p == '>') { append = 1; (*p)++; }
        int is_eof = 0;
        char *w = read_word(p, &is_eof, errbuf);
        if (!w) { snprintf(errbuf, 128, "expected file after '>'"); return -1; }
        free(cmd->out_file);
        cmd->out_file = w;
        cmd->out_append = append;
        return 1;
    }
    if (**p == '2' && (*p)[1] == '>') {
        (*p) += 2;
        int is_eof = 0;
        char *w = read_word(p, &is_eof, errbuf);
        if (!w) { snprintf(errbuf, 128, "expected file after '2>'"); return -1; }
        free(cmd->err_file);
        cmd->err_file = w;
        return 1;
    }
    return 0;
}

/* free all argv/redirs in a cmd */
static void cmd_free(kirsh_cmd_t *c)
{
    for (int i = 0; i < c->argc; i++) { free(c->argv[i]); c->argv[i] = NULL; }
    free(c->in_file); free(c->out_file); free(c->err_file);
    c->in_file = c->out_file = c->err_file = NULL;
    c->argc = 0;
}

int kirsh_parse(const char *line, kirsh_parsed_t *out, char errbuf[128])
{
    memset(out, 0, sizeof *out);
    const char *p = line;

    int ci = 0;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0' || *p == '#') break;

        if (ci >= KIRSH_MAX_PIPELINE) { snprintf(errbuf, 128, "pipeline too long"); goto err; }
        kirsh_cmd_t *c = &out->pipeline.cmds[ci];

        for (;;) {
            while (*p && isspace((unsigned char)*p)) p++;
            if (*p == '\0' || *p == '#' || *p == '|') break;
            int r = parse_redir(&p, c, errbuf);
            if (r < 0) goto err;
            if (r == 1) continue;
            int is_eof = 0;
            char *w = read_word(&p, &is_eof, errbuf);
            if (!w) {
                if (is_eof) break;
                goto err;
            }
            if (c->argc >= KIRSH_MAX_ARGS) {
                free(w);
                snprintf(errbuf, 128, "too many args");
                goto err;
            }
            c->argv[c->argc++] = w;
        }
        c->argv[c->argc] = NULL;

        if (c->argc == 0 && !c->in_file && !c->out_file && !c->err_file) {
            /* empty command — only allowed before EOF */
            if (*p != '\0' && *p != '#') {
                snprintf(errbuf, 128, "empty command before '%c'", *p);
                goto err;
            }
            break;
        }

        ci++;
        if (*p == '|') {
            p++;
            /* require another command */
            while (*p && isspace((unsigned char)*p)) p++;
            if (*p == '\0' || *p == '|' || *p == '#') {
                snprintf(errbuf, 128, "pipe at end of input");
                goto err;
            }
        }
    }
    out->pipeline.n = ci;
    return 0;

err:
    for (int i = 0; i <= ci && i < KIRSH_MAX_PIPELINE; i++) cmd_free(&out->pipeline.cmds[i]);
    out->pipeline.n = 0;
    return -1;
}

void kirsh_parsed_free(kirsh_parsed_t *p)
{
    if (!p) return;
    for (int i = 0; i < p->pipeline.n; i++) cmd_free(&p->pipeline.cmds[i]);
    p->pipeline.n = 0;
}
