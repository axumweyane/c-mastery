/*
 * worker.c — pulls fds off the queue, serves keep-alive requests until
 * the client closes or we hit the configured timeout.
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include "../include/htsrv.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

extern htsrv_queue g_queue;

static void rfc1123_now(char buf[64])
{
    time_t t = time(NULL); struct tm tmv; gmtime_r(&t, &tmv);
    strftime(buf, 64, "%a, %d %b %Y %H:%M:%S GMT", &tmv);
}

static const char *mime_for(const char *p)
{
    const char *d = strrchr(p, '.'); if (!d) return "application/octet-stream";
    if (!strcmp(d, ".html") || !strcmp(d, ".htm")) return "text/html; charset=utf-8";
    if (!strcmp(d, ".txt"))  return "text/plain; charset=utf-8";
    if (!strcmp(d, ".css"))  return "text/css";
    if (!strcmp(d, ".js"))   return "application/javascript";
    if (!strcmp(d, ".json")) return "application/json";
    if (!strcmp(d, ".png"))  return "image/png";
    if (!strcmp(d, ".jpg"))  return "image/jpeg";
    return "application/octet-stream";
}

static int write_all(int fd, const void *buf, size_t n)
{
    const char *p = buf;
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) { if (errno == EINTR) continue; return -1; }
        p += w; n -= (size_t)w;
    }
    return 0;
}

static int send_resp(int fd, int code, const char *reason,
                     const char *ctype, const char *body, size_t blen,
                     int keep_alive)
{
    char date[64]; rfc1123_now(date);
    char hdr[640];
    int n = snprintf(hdr, sizeof hdr,
        "HTTP/1.1 %d %s\r\n"
        "Server: httpd-pro/0.1\r\n"
        "Date: %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: %s\r\n"
        "\r\n",
        code, reason, date, ctype, blen, keep_alive ? "keep-alive" : "close");
    if (n < 0 || (size_t)n >= sizeof hdr) return -1;
    if (write_all(fd, hdr, (size_t)n) < 0) return -1;
    if (body && blen > 0 && write_all(fd, body, blen) < 0) return -1;
    return 0;
}

static int send_text(int fd, int code, const char *reason, const char *msg, int ka)
{
    return send_resp(fd, code, reason, "text/plain; charset=utf-8", msg, strlen(msg), ka);
}

static int safe_resolve(const char *url_path, char out[PATH_MAX], const char *docroot)
{
    if (*url_path == '/') url_path++;
    if (*url_path == '\0') url_path = "index.html";
    if (strstr(url_path, "..")) return -1;
    char candidate[PATH_MAX];
    int n = snprintf(candidate, sizeof candidate, "%s/%s", docroot, url_path);
    if (n < 0 || (size_t)n >= sizeof candidate) return -1;
    char rp_doc[PATH_MAX], rp_req[PATH_MAX];
    if (!realpath(docroot, rp_doc)) return -1;
    if (!realpath(candidate, rp_req)) return -2;
    size_t L = strlen(rp_doc);
    if (strncmp(rp_req, rp_doc, L) != 0) return -1;
    if (rp_req[L] != '\0' && rp_req[L] != '/') return -1;
    snprintf(out, PATH_MAX, "%s", rp_req);
    return 0;
}

static int route(int fd, htsrv_request_t *req, int ka)
{
    /* /api/kv  and /api/kv/<key> */
    if (strncmp(req->path, "/api/kv", 7) == 0) {
        const char *rest = req->path + 7;
        if (*rest == '\0' || (*rest == '/' && rest[1] == '\0')) {
            if (strcmp(req->method, "GET") != 0)
                return send_text(fd, 405, "Method Not Allowed", "GET only\n", ka);
            size_t L = 0;
            char *body = htsrv_kv_dump_json(&L);
            int rc = send_resp(fd, 200, "OK", "application/json", body ? body : "{}", body ? L : 2, ka);
            free(body);
            return rc;
        }
        if (*rest != '/') return send_text(fd, 404, "Not Found", "no\n", ka);
        const char *key = rest + 1;
        if (*key == '\0' || strchr(key, '/'))
            return send_text(fd, 404, "Not Found", "bad key\n", ka);
        if (strcmp(req->method, "GET") == 0) {
            size_t L = 0;
            char *v = htsrv_kv_get(key, &L);
            if (!v) return send_text(fd, 404, "Not Found", "no such key\n", ka);
            size_t jl = 0;
            char *json = htsrv_kv_single_json(key, v, L, &jl);
            free(v);
            if (!json) return send_text(fd, 500, "ISE", "oom\n", ka);
            int rc = send_resp(fd, 200, "OK", "application/json", json, jl, ka);
            free(json);
            return rc;
        }
        if (strcmp(req->method, "PUT") == 0) {
            int r = htsrv_kv_put(key, req->body ? req->body : "", req->body_len);
            if (r < 0) return send_text(fd, 500, "ISE", "kv full\n", ka);
            if (r == 1) return send_text(fd, 201, "Created", "created\n", ka);
            return send_text(fd, 200, "OK", "updated\n", ka);
        }
        if (strcmp(req->method, "DELETE") == 0) {
            if (htsrv_kv_del(key)) return send_text(fd, 204, "No Content", "", ka);
            return send_text(fd, 404, "Not Found", "no such key\n", ka);
        }
        return send_text(fd, 405, "Method Not Allowed", "GET/PUT/DELETE only\n", ka);
    }

    if (strcmp(req->path, "/time") == 0 && strcmp(req->method, "GET") == 0) {
        char body[128];
        int n = snprintf(body, sizeof body, "{\"unix_time\":%lld}\n", (long long)time(NULL));
        return send_resp(fd, 200, "OK", "application/json", body, (size_t)n, ka);
    }
    if (strcmp(req->method, "GET") != 0)
        return send_text(fd, 405, "Method Not Allowed", "GET only\n", ka);

    char fs[PATH_MAX];
    int sr = safe_resolve(req->path, fs, g_cfg.docroot);
    if (sr == -1) return send_text(fd, 403, "Forbidden", "forbidden\n", ka);
    if (sr == -2) return send_text(fd, 404, "Not Found", "not found\n", ka);

    struct stat st;
    if (stat(fs, &st) < 0 || !S_ISREG(st.st_mode))
        return send_text(fd, 404, "Not Found", "not found\n", ka);
    if ((size_t)st.st_size > 4UL * 1024 * 1024)
        return send_text(fd, 413, "Payload Too Large", "too big\n", ka);

    int ffd = open(fs, O_RDONLY);
    if (ffd < 0) return send_text(fd, 500, "ISE", "open failed\n", ka);
    char *body = malloc((size_t)st.st_size + 1);
    if (!body) { close(ffd); return send_text(fd, 500, "ISE", "oom\n", ka); }
    size_t got = 0;
    while ((ssize_t)got < st.st_size) {
        ssize_t r = read(ffd, body + got, (size_t)st.st_size - got);
        if (r < 0) { if (errno == EINTR) continue; close(ffd); free(body); return send_text(fd, 500, "ISE", "read err\n", ka); }
        if (r == 0) break;
        got += (size_t)r;
    }
    close(ffd);
    int rc = send_resp(fd, 200, "OK", mime_for(fs), body, got, ka);
    free(body);
    return rc;
}

static void req_free(htsrv_request_t *req)
{
    for (int i = 0; i < req->n_headers; i++) {
        free(req->headers[i].name); free(req->headers[i].value);
    }
    free(req->body);
    req->body = NULL; req->n_headers = 0;
}

static void serve_conn(int fd)
{
    char buf[HTSRV_MAX_HDRLEN];
    size_t len = 0;
    struct timeval tv = { .tv_sec = g_cfg.keep_alive_timeout, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    for (;;) {
        /* read more bytes until headers complete */
        htsrv_request_t req = {0};
        ssize_t body_off = 0;
        for (;;) {
            body_off = htsrv_parse_request(buf, len, &req);
            if (body_off > 0) break;
            if (body_off < 0) { send_text(fd, 400, "Bad Request", "bad\n", 0); return; }
            if (len + 1 >= sizeof buf) { send_text(fd, 413, "Headers Too Large", "headers too big\n", 0); return; }
            ssize_t r = read(fd, buf + len, sizeof buf - len);
            if (r <= 0) return;
            len += (size_t)r;
        }

        /* Optional body via Content-Length */
        const char *cl = htsrv_header(&req, "Content-Length");
        size_t want = cl ? (size_t)atol(cl) : 0;
        if (want > HTSRV_MAX_BODY) { send_text(fd, 413, "Payload Too Large", "body too big\n", 0); req_free(&req); return; }
        if (want > 0) {
            req.body = malloc(want);
            if (!req.body) { send_text(fd, 500, "ISE", "oom\n", 0); req_free(&req); return; }
            size_t have = len - (size_t)body_off;
            if (have > want) have = want;
            memcpy(req.body, buf + body_off, have);
            req.body_len = have;
            while (req.body_len < want) {
                ssize_t r = read(fd, req.body + req.body_len, want - req.body_len);
                if (r <= 0) { req_free(&req); return; }
                req.body_len += (size_t)r;
            }
        }

        /* Keep-alive decision */
        const char *conn = htsrv_header(&req, "Connection");
        int ka = 1;
        if (strcmp(req.version, "HTTP/1.0") == 0) ka = 0;
        if (conn && strcasecmp(conn, "close") == 0) ka = 0;

        route(fd, &req, ka);

        /* shift any leftover bytes (next pipelined request) */
        size_t consumed = (size_t)body_off + want;
        if (consumed < len) memmove(buf, buf + consumed, len - consumed);
        len -= consumed;
        req_free(&req);

        if (!ka) return;
    }
}

void *htsrv_worker(void *arg)
{
    (void)arg;
    for (;;) {
        int fd = htsrv_queue_pop(&g_queue);
        if (fd < 0) break;
        serve_conn(fd);
        close(fd);
    }
    return NULL;
}
