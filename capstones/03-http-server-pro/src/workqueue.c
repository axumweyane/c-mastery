/*
 * workqueue.c — bounded multi-producer/multi-consumer queue of ints.
 *
 * Producers (the accept loop) call push(); consumers (worker threads)
 * call pop(). On close(), in-flight pops still drain the queue; new
 * pushes return error; pops on empty closed queue return -1.
 */

#define _POSIX_C_SOURCE 200809L

#include "../include/htsrv.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

int htsrv_queue_init(htsrv_queue *q, size_t cap)
{
    memset(q, 0, sizeof *q);
    q->fds = malloc(cap * sizeof *q->fds);
    if (!q->fds) return -1;
    q->cap = cap;
    pthread_mutex_init(&q->mu, NULL);
    pthread_cond_init(&q->not_full, NULL);
    pthread_cond_init(&q->not_empty, NULL);
    return 0;
}

void htsrv_queue_destroy(htsrv_queue *q)
{
    pthread_mutex_destroy(&q->mu);
    pthread_cond_destroy(&q->not_full);
    pthread_cond_destroy(&q->not_empty);
    free(q->fds);
    q->fds = NULL;
}

int htsrv_queue_push(htsrv_queue *q, int fd)
{
    pthread_mutex_lock(&q->mu);
    while (q->size == q->cap && !q->closed) {
        pthread_cond_wait(&q->not_full, &q->mu);
    }
    if (q->closed) { pthread_mutex_unlock(&q->mu); return -1; }
    q->fds[q->tail] = fd;
    q->tail = (q->tail + 1) % q->cap;
    q->size++;
    pthread_cond_signal(&q->not_empty);
    pthread_mutex_unlock(&q->mu);
    return 0;
}

int htsrv_queue_pop(htsrv_queue *q)
{
    pthread_mutex_lock(&q->mu);
    while (q->size == 0 && !q->closed) {
        pthread_cond_wait(&q->not_empty, &q->mu);
    }
    if (q->size == 0 && q->closed) { pthread_mutex_unlock(&q->mu); return -1; }
    int fd = q->fds[q->head];
    q->head = (q->head + 1) % q->cap;
    q->size--;
    pthread_cond_signal(&q->not_full);
    pthread_mutex_unlock(&q->mu);
    return fd;
}

void htsrv_queue_close(htsrv_queue *q)
{
    pthread_mutex_lock(&q->mu);
    q->closed = 1;
    pthread_cond_broadcast(&q->not_empty);
    pthread_cond_broadcast(&q->not_full);
    pthread_mutex_unlock(&q->mu);
}
