/*
 * challenge.c — single-threaded epoll-based HTTP server.
 *
 * Same routes as httpd.c, but uses epoll(7) to multiplex hundreds of
 * connections in one thread. Per-connection state lives in a conn_t
 * keyed by fd in conns[].
 *
 * Build with: -O2 -g (sanitizers work fine on epoll code).
 *
 * Routes / behavior identical to httpd.c so test.sh can use the same
 * checks against both binaries.
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_FD     4096
#define BUF_CAP    16384

static const char *DOCROOT = "www";
static volatile sig_atomic_t g_running = 1;
static void on_sigint(int sig) { (void)sig; g_running = 0; }

typedef enum { ST_READ_HEADERS, ST_WRITING, ST_DONE } cstate_t;

typedef struct {
    int        fd;
    cstate_t   state;
    char      *rbuf;     /* incoming request bytes */
    size_t     rlen;
    char      *wbuf;     /* outgoing response */
    size_t     wlen;
    size_t     woff;
} conn_t;

static conn_t *conns[MAX_FD];

static int set_nonblock(int fd)
{
    int fl = fcntl(fd, F_GETFL);
    if (fl < 0) return -1;
    return fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

/* Returns 0 ok, -1 escapes (forbidden), -2 doesn't exist (404). */
static int safe_resolve(const char *url_path, char out[PATH_MAX])
{
    if (*url_path == '/') url_path++;
    if (*url_path == '\0') url_path = "index.html";
    if (strstr(url_path, "..")) return -1;
    char candidate[PATH_MAX];
    int n = snprintf(candidate, sizeof candidate, "%s/%s", DOCROOT, url_path);
    if (n < 0 || (size_t)n >= sizeof candidate) return -1;
    char rp_doc[PATH_MAX], rp_req[PATH_MAX];
    if (!realpath(DOCROOT, rp_doc)) return -1;
    if (!realpath(candidate, rp_req)) return -2;
    size_t L = strlen(rp_doc);
    if (strncmp(rp_req, rp_doc, L) != 0) return -1;
    if (rp_req[L] != '\0' && rp_req[L] != '/') return -1;
    snprintf(out, PATH_MAX, "%s", rp_req);
    return 0;
}

static const char *mime_for(const char *path)
{
    const char *dot = strrchr(path, '.'); if (!dot) return "application/octet-stream";
    if (!strcmp(dot, ".html") || !strcmp(dot, ".htm")) return "text/html; charset=utf-8";
    if (!strcmp(dot, ".txt"))  return "text/plain; charset=utf-8";
    if (!strcmp(dot, ".css"))  return "text/css";
    if (!strcmp(dot, ".js"))   return "application/javascript";
    if (!strcmp(dot, ".json")) return "application/json";
    if (!strcmp(dot, ".png"))  return "image/png";
    if (!strcmp(dot, ".jpg"))  return "image/jpeg";
    return "application/octet-stream";
}

static void rfc1123_now(char buf[64])
{
    time_t t = time(NULL); struct tm tmv; gmtime_r(&t, &tmv);
    strftime(buf, 64, "%a, %d %b %Y %H:%M:%S GMT", &tmv);
}

/* Compose the full response into c->wbuf. The status header + body live in
 * the same allocation so we get a single write loop. */
static int respond(conn_t *c, int code, const char *reason,
                   const char *ctype, const char *body, size_t blen)
{
    char date[64]; rfc1123_now(date);
    char hdr[512];
    int n = snprintf(hdr, sizeof hdr,
        "HTTP/1.0 %d %s\r\n"
        "Server: tiny-httpd-epoll/0.1\r\n"
        "Date: %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n",
        code, reason, date, ctype, blen);
    if (n < 0 || (size_t)n >= sizeof hdr) return -1;
    size_t total = (size_t)n + blen;
    c->wbuf = malloc(total);
    if (!c->wbuf) return -1;
    memcpy(c->wbuf, hdr, (size_t)n);
    if (body && blen > 0) memcpy(c->wbuf + n, body, blen);
    c->wlen = total;
    c->woff = 0;
    c->state = ST_WRITING;
    return 0;
}

static int respond_text(conn_t *c, int code, const char *reason, const char *msg)
{
    return respond(c, code, reason, "text/plain; charset=utf-8", msg, strlen(msg));
}

/* Once we have the full request, parse + dispatch. Returns 0 on success
 * (response buffered into wbuf), -1 on hard error. */
static int dispatch(conn_t *c)
{
    char method[8] = {0}, path[1024] = {0}, ver[16] = {0};
    if (sscanf(c->rbuf, "%7s %1023s %15s", method, path, ver) != 3)
        return respond_text(c, 400, "Bad Request", "bad request\n");
    if (strcmp(method, "GET") != 0)
        return respond_text(c, 405, "Method Not Allowed", "only GET\n");
    char *q = strchr(path, '?'); if (q) *q = '\0';

    if (strcmp(path, "/time") == 0) {
        char body[128]; int n = snprintf(body, sizeof body, "{\"unix_time\":%lld}\n", (long long)time(NULL));
        return respond(c, 200, "OK", "application/json", body, (size_t)n);
    }
    if (strcmp(path, "/slow") == 0) {
        struct timespec ts = { .tv_sec = 0, .tv_nsec = 100 * 1000 * 1000 };
        nanosleep(&ts, NULL);
        return respond(c, 200, "OK", "text/plain", "slow\n", 5);
    }

    char fs[PATH_MAX];
    int sr = safe_resolve(path, fs);
    if (sr == -1) return respond_text(c, 403, "Forbidden", "forbidden\n");
    if (sr == -2) return respond_text(c, 404, "Not Found", "not found\n");
    struct stat st;
    if (stat(fs, &st) < 0 || !S_ISREG(st.st_mode))
        return respond_text(c, 404, "Not Found", "not found\n");
    if ((size_t)st.st_size > 4 * 1024 * 1024)
        return respond_text(c, 413, "Payload Too Large", "file too large\n");
    int ffd = open(fs, O_RDONLY);
    if (ffd < 0) return respond_text(c, 500, "ISE", "open failed\n");
    char *body = malloc((size_t)st.st_size + 1);
    if (!body) { close(ffd); return respond_text(c, 500, "ISE", "oom\n"); }
    ssize_t got = read(ffd, body, (size_t)st.st_size);
    close(ffd);
    if (got != st.st_size) { free(body); return respond_text(c, 500, "ISE", "short read\n"); }
    int rc = respond(c, 200, "OK", mime_for(fs), body, (size_t)got);
    free(body);
    return rc;
}

static void conn_free(int ep, conn_t *c)
{
    if (!c) return;
    epoll_ctl(ep, EPOLL_CTL_DEL, c->fd, NULL);
    close(c->fd);
    free(c->rbuf);
    free(c->wbuf);
    conns[c->fd] = NULL;
    free(c);
}

/* Reading more data into a connection. After we see "\r\n\r\n" we dispatch. */
static int on_readable(int ep, conn_t *c)
{
    for (;;) {
        if (c->rlen + 1024 > BUF_CAP) {
            /* request too large */
            respond_text(c, 413, "Payload Too Large", "headers too big\n");
            struct epoll_event ev = { .events = EPOLLOUT, .data.fd = c->fd };
            epoll_ctl(ep, EPOLL_CTL_MOD, c->fd, &ev);
            return 0;
        }
        ssize_t r = read(c->fd, c->rbuf + c->rlen, BUF_CAP - c->rlen);
        if (r > 0) {
            c->rlen += (size_t)r;
            c->rbuf[c->rlen] = '\0';
            if (strstr(c->rbuf, "\r\n\r\n")) break;
            continue;
        }
        if (r == 0) {
            /* peer closed before complete request */
            return -1;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
        if (errno == EINTR) continue;
        return -1;
    }
    if (dispatch(c) < 0) return -1;
    struct epoll_event ev = { .events = EPOLLOUT, .data.fd = c->fd };
    epoll_ctl(ep, EPOLL_CTL_MOD, c->fd, &ev);
    return 0;
}

static int on_writable(conn_t *c)
{
    while (c->woff < c->wlen) {
        ssize_t w = write(c->fd, c->wbuf + c->woff, c->wlen - c->woff);
        if (w > 0) { c->woff += (size_t)w; continue; }
        if (w < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
            if (errno == EINTR) continue;
            return -1;
        }
    }
    c->state = ST_DONE;
    return 1;   /* signal: time to close */
}

int main(int argc, char **argv)
{
    if (argc < 2) { fputs("usage: httpd_epoll <port> [docroot=www]\n", stderr); return 1; }
    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) { fputs("bad port\n", stderr); return 1; }
    if (argc >= 3) DOCROOT = argv[2];

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_sigint); signal(SIGTERM, on_sigint);

    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) { perror("socket"); return 2; }
    int yes = 1; setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    set_nonblock(lfd);
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK), .sin_port = htons((uint16_t)port) };
    if (bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 2; }
    if (listen(lfd, 64) < 0) { perror("listen"); return 2; }

    int ep = epoll_create1(EPOLL_CLOEXEC);
    if (ep < 0) { perror("epoll_create1"); return 2; }
    struct epoll_event lev = { .events = EPOLLIN, .data.fd = lfd };
    epoll_ctl(ep, EPOLL_CTL_ADD, lfd, &lev);

    fprintf(stderr, "httpd_epoll serving %s on http://127.0.0.1:%d\n", DOCROOT, port);

    struct epoll_event events[64];
    while (g_running) {
        int n = epoll_wait(ep, events, 64, 200);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait"); break;
        }
        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;
            if (fd == lfd) {
                for (;;) {
                    struct sockaddr_in caddr; socklen_t clen = sizeof caddr;
                    int cfd = accept(lfd, (struct sockaddr *)&caddr, &clen);
                    if (cfd < 0) { if (errno == EAGAIN || errno == EWOULDBLOCK) break; perror("accept"); break; }
                    if (cfd >= MAX_FD) { close(cfd); continue; }
                    set_nonblock(cfd);
                    conn_t *c = calloc(1, sizeof *c);
                    if (!c) { close(cfd); continue; }
                    c->fd = cfd; c->state = ST_READ_HEADERS;
                    c->rbuf = malloc(BUF_CAP);
                    if (!c->rbuf) { close(cfd); free(c); continue; }
                    conns[cfd] = c;
                    struct epoll_event ev = { .events = EPOLLIN, .data.fd = cfd };
                    epoll_ctl(ep, EPOLL_CTL_ADD, cfd, &ev);
                }
            } else {
                conn_t *c = conns[fd];
                if (!c) continue;
                if (events[i].events & EPOLLIN) {
                    if (on_readable(ep, c) < 0) { conn_free(ep, c); continue; }
                }
                if (events[i].events & EPOLLOUT) {
                    int rc = on_writable(c);
                    if (rc != 0) conn_free(ep, c);
                }
                if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                    conn_free(ep, c);
                }
            }
        }
    }

    /* shutdown: close all open connections */
    for (int i = 0; i < MAX_FD; i++) if (conns[i]) conn_free(ep, conns[i]);
    close(ep);
    close(lfd);
    return 0;
}
