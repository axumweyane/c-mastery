/*
 * httpd.c — single-threaded blocking HTTP/1.0 server.
 *
 *   ./httpd <port> [docroot=www]
 *
 * Accepts one connection at a time. While one client is being served,
 * other connections wait in the listen queue. Sufficient for ~1 req/sec.
 *
 * Closes the connection after each response (HTTP/1.0 semantics, no
 * keep-alive). This is the simplest correct behavior.
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

/* ---------- helpers ---------- */

static const char *DOCROOT = "www";
static volatile sig_atomic_t g_running = 1;

static void on_sigint(int sig) { (void)sig; g_running = 0; }

/* Resolve `path` against DOCROOT.
 * Returns:
 *    0   = resolved cleanly into out[]
 *   -1   = path escapes docroot (FORBIDDEN)
 *   -2   = path doesn't exist (NOT FOUND) */
static int safe_resolve(const char *url_path, char out[PATH_MAX])
{
    if (*url_path == '/') url_path++;
    if (*url_path == '\0') url_path = "index.html";

    /* Reject ".." segments lexically — even if the file doesn't exist, the
     * intent matters (test 403). */
    if (strstr(url_path, "..")) return -1;

    char candidate[PATH_MAX];
    int n = snprintf(candidate, sizeof candidate, "%s/%s", DOCROOT, url_path);
    if (n < 0 || (size_t)n >= sizeof candidate) return -1;

    char rp_doc[PATH_MAX];
    if (!realpath(DOCROOT, rp_doc)) return -1;
    char rp_req[PATH_MAX];
    if (!realpath(candidate, rp_req)) return -2;   /* path doesn't exist */

    size_t L = strlen(rp_doc);
    if (strncmp(rp_req, rp_doc, L) != 0) return -1;
    if (rp_req[L] != '\0' && rp_req[L] != '/') return -1;

    snprintf(out, PATH_MAX, "%s", rp_req);
    return 0;
}

static const char *mime_for(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (strcmp(dot, ".html") == 0) return "text/html; charset=utf-8";
    if (strcmp(dot, ".htm")  == 0) return "text/html; charset=utf-8";
    if (strcmp(dot, ".txt")  == 0) return "text/plain; charset=utf-8";
    if (strcmp(dot, ".css")  == 0) return "text/css";
    if (strcmp(dot, ".js")   == 0) return "application/javascript";
    if (strcmp(dot, ".json") == 0) return "application/json";
    if (strcmp(dot, ".png")  == 0) return "image/png";
    if (strcmp(dot, ".jpg")  == 0) return "image/jpeg";
    if (strcmp(dot, ".gif")  == 0) return "image/gif";
    return "application/octet-stream";
}

/* Write all bytes, looping past EINTR/short writes. */
static int write_all(int fd, const void *buf, size_t n)
{
    const char *p = buf;
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += w; n -= (size_t)w;
    }
    return 0;
}

static void rfc1123_now(char buf[64])
{
    time_t t = time(NULL);
    struct tm tmv;
    gmtime_r(&t, &tmv);
    strftime(buf, 64, "%a, %d %b %Y %H:%M:%S GMT", &tmv);
}

static int send_status(int fd, int code, const char *reason,
                       const char *content_type, const char *body, size_t blen)
{
    char date[64]; rfc1123_now(date);
    char head[512];
    int n = snprintf(head, sizeof head,
        "HTTP/1.0 %d %s\r\n"
        "Server: tiny-httpd/0.1\r\n"
        "Date: %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n",
        code, reason, date, content_type, blen);
    if (n < 0 || (size_t)n >= sizeof head) return -1;
    if (write_all(fd, head, (size_t)n) < 0) return -1;
    if (body && blen > 0 && write_all(fd, body, blen) < 0) return -1;
    return 0;
}

static void send_text(int fd, int code, const char *reason, const char *msg)
{
    send_status(fd, code, reason, "text/plain; charset=utf-8", msg, strlen(msg));
}

/* ---------- request parsing ---------- */

typedef struct {
    char method[8];
    char path[1024];
    char version[16];
} request_t;

/* Reads request headers from fd into buf (size cap). Returns the offset
 * past the "\r\n\r\n" header terminator on success, or -1 on error. */
static ssize_t read_request_headers(int fd, char *buf, size_t cap)
{
    size_t n = 0;
    while (n + 1 < cap) {
        ssize_t r = read(fd, buf + n, cap - n - 1);
        if (r < 0) { if (errno == EINTR) continue; return -1; }
        if (r == 0) break;
        n += (size_t)r;
        buf[n] = '\0';
        char *p = strstr(buf, "\r\n\r\n");
        if (p) return (ssize_t)((p + 4) - buf);
    }
    return -1;
}

static int parse_request_line(const char *line, request_t *out)
{
    /* "METHOD SP PATH SP VERSION CRLF" */
    int n = sscanf(line, "%7s %1023s %15s", out->method, out->path, out->version);
    if (n != 3) return -1;
    return 0;
}

/* ---------- routing ---------- */

static int handle_time(int fd)
{
    char body[128];
    time_t t = time(NULL);
    int n = snprintf(body, sizeof body, "{\"unix_time\":%lld}\n", (long long)t);
    if (n < 0) return -1;
    return send_status(fd, 200, "OK", "application/json", body, (size_t)n);
}

static int handle_slow(int fd)
{
    /* Useful to demonstrate why blocking servers can't scale: while one
     * client is on /slow, no one else gets served. */
    struct timespec ts = { .tv_sec = 0, .tv_nsec = 100 * 1000 * 1000 };
    nanosleep(&ts, NULL);
    return send_status(fd, 200, "OK", "text/plain", "slow\n", 5);
}

static int handle_file(int fd, const char *url_path)
{
    char fs[PATH_MAX];
    int sr = safe_resolve(url_path, fs);
    if (sr == -1) { send_text(fd, 403, "Forbidden", "forbidden\n"); return 0; }
    if (sr == -2) { send_text(fd, 404, "Not Found", "not found\n"); return 0; }
    struct stat st;
    if (stat(fs, &st) < 0 || !S_ISREG(st.st_mode)) {
        send_text(fd, 404, "Not Found", "not found\n");
        return 0;
    }
    int ffd = open(fs, O_RDONLY);
    if (ffd < 0) {
        send_text(fd, 500, "Internal Server Error", "open failed\n");
        return 0;
    }
    /* slurp into memory (small files only — for serving big ones we'd
     * sendfile(2). Capped at 4 MB so the server doesn't OOM on a curl. */
    size_t sz = (size_t)st.st_size;
    if (sz > 4 * 1024 * 1024) {
        close(ffd);
        send_text(fd, 413, "Payload Too Large", "file too large\n");
        return 0;
    }
    char *body = malloc(sz);
    if (!body) { close(ffd); send_text(fd, 500, "ISE", "oom\n"); return 0; }
    size_t got = 0;
    while (got < sz) {
        ssize_t r = read(ffd, body + got, sz - got);
        if (r < 0) { if (errno == EINTR) continue; close(ffd); free(body); send_text(fd, 500, "ISE", "read err\n"); return 0; }
        if (r == 0) break;
        got += (size_t)r;
    }
    close(ffd);
    int rc = send_status(fd, 200, "OK", mime_for(fs), body, got);
    free(body);
    return rc;
}

static void serve(int cfd)
{
    char buf[8192];
    ssize_t hdr_end = read_request_headers(cfd, buf, sizeof buf);
    if (hdr_end <= 0) { send_text(cfd, 400, "Bad Request", "bad request\n"); return; }

    request_t r = {0};
    if (parse_request_line(buf, &r) < 0) {
        send_text(cfd, 400, "Bad Request", "bad request line\n"); return;
    }
    if (strcmp(r.method, "GET") != 0) {
        send_text(cfd, 405, "Method Not Allowed", "only GET\n"); return;
    }
    /* strip query string */
    char *q = strchr(r.path, '?');
    if (q) *q = '\0';

    if (strcmp(r.path, "/time") == 0)      { handle_time(cfd);             return; }
    if (strcmp(r.path, "/slow") == 0)      { handle_slow(cfd);             return; }
    handle_file(cfd, r.path);
}

/* ---------- main loop ---------- */

int main(int argc, char **argv)
{
    if (argc < 2) { fputs("usage: httpd <port> [docroot=www]\n", stderr); return 1; }
    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) { fputs("bad port\n", stderr); return 1; }
    if (argc >= 3) DOCROOT = argv[2];

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_sigint);
    signal(SIGTERM, on_sigint);

    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) { perror("socket"); return 2; }
    int yes = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)port);
    if (bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); close(lfd); return 2; }
    if (listen(lfd, 16) < 0) { perror("listen"); close(lfd); return 2; }

    fprintf(stderr, "httpd serving %s on http://127.0.0.1:%d\n", DOCROOT, port);

    while (g_running) {
        struct sockaddr_in caddr;
        socklen_t clen = sizeof caddr;
        int cfd = accept(lfd, (struct sockaddr *)&caddr, &clen);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            perror("accept"); break;
        }
        serve(cfd);
        close(cfd);
    }
    close(lfd);
    return 0;
}
