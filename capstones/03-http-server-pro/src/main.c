/*
 * main.c — process entry: parse argv, create the work queue and worker
 * pool, accept connections in a loop, hand them off to the queue.
 *
 * Clean shutdown on SIGINT/SIGTERM: close the listening socket, mark the
 * queue as closed (which signals workers to drain & exit), join workers.
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include "../include/htsrv.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

htsrv_config_t g_cfg = {
    .port = 0,
    .bind_addr = "127.0.0.1",
    .docroot = "www",
    .workers = 4,
    .keep_alive_timeout = 5,
};

htsrv_queue g_queue;
static volatile sig_atomic_t g_stop = 0;
static int g_listen_fd = -1;

static void on_sig(int sig)
{
    (void)sig;
    g_stop = 1;
    if (g_listen_fd >= 0) shutdown(g_listen_fd, SHUT_RDWR);
}

static void usage(FILE *f)
{
    fputs(
        "usage: httpd-pro [-p PORT] [-b ADDR] [-d DOCROOT] [-w WORKERS]\n"
        "                 [-t KEEPALIVE_SEC]\n"
        "  positional: PORT DOCROOT (for compat)\n",
        f);
}

int main(int argc, char **argv)
{
    /* Parse: first positional (if any) = port, second = docroot, then flags. */
    int ai = 1;
    if (ai < argc && argv[ai][0] != '-') { g_cfg.port = atoi(argv[ai]); ai++; }
    if (ai < argc && argv[ai][0] != '-') { g_cfg.docroot = argv[ai]; ai++; }
    for (int i = ai; i < argc; i++) {
        if      (!strcmp(argv[i], "-p") && i + 1 < argc) g_cfg.port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-b") && i + 1 < argc) g_cfg.bind_addr = argv[++i];
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) g_cfg.docroot = argv[++i];
        else if (!strcmp(argv[i], "-w") && i + 1 < argc) g_cfg.workers = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) g_cfg.keep_alive_timeout = atoi(argv[++i]);
        else { usage(stderr); return 1; }
    }
    if (g_cfg.port <= 0 || g_cfg.port > 65535) { usage(stderr); return 1; }
    if (g_cfg.workers <= 0 || g_cfg.workers > 256) g_cfg.workers = 4;

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa = {0};
    sa.sa_handler = on_sig;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    htsrv_kv_init();
    if (htsrv_queue_init(&g_queue, 128) < 0) { fputs("queue init failed\n", stderr); return 2; }

    pthread_t *tids = calloc((size_t)g_cfg.workers, sizeof *tids);
    if (!tids) { htsrv_queue_destroy(&g_queue); return 2; }
    for (int i = 0; i < g_cfg.workers; i++) {
        if (pthread_create(&tids[i], NULL, htsrv_worker, NULL) != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(errno));
            for (int j = 0; j < i; j++) pthread_join(tids[j], NULL);
            free(tids); htsrv_queue_destroy(&g_queue); return 2;
        }
    }

    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) { perror("socket"); goto stop; }
    int yes = 1; setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    if (inet_pton(AF_INET, g_cfg.bind_addr, &addr.sin_addr) != 1) { fputs("bad bind addr\n", stderr); close(lfd); goto stop; }
    addr.sin_port = htons((uint16_t)g_cfg.port);
    if (bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); close(lfd); goto stop; }
    if (listen(lfd, 128) < 0) { perror("listen"); close(lfd); goto stop; }
    g_listen_fd = lfd;

    fprintf(stderr, "httpd-pro: %d workers, http://%s:%d/ (docroot=%s)\n",
            g_cfg.workers, g_cfg.bind_addr, g_cfg.port, g_cfg.docroot);

    while (!g_stop) {
        struct sockaddr_in caddr; socklen_t clen = sizeof caddr;
        int cfd = accept(lfd, (struct sockaddr *)&caddr, &clen);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            if (g_stop) break;
            perror("accept"); continue;
        }
        if (htsrv_queue_push(&g_queue, cfd) < 0) {
            close(cfd);
            break;
        }
    }
    close(lfd);

stop:
    htsrv_queue_close(&g_queue);
    for (int i = 0; i < g_cfg.workers; i++) pthread_join(tids[i], NULL);
    free(tids);
    htsrv_queue_destroy(&g_queue);
    htsrv_kv_free();
    return 0;
}
