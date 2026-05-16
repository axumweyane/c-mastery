#ifndef HTSRV_H
#define HTSRV_H

#include <pthread.h>
#include <stddef.h>
#include <sys/types.h>

#define HTSRV_MAX_HEADERS  32
#define HTSRV_MAX_HDRLEN   8192
#define HTSRV_MAX_BODY     (1024 * 1024)
#define HTSRV_MAX_URI      1024

/* ----- bounded MPMC work queue ----- */

typedef struct {
    int      *fds;
    size_t    cap;
    size_t    head, tail, size;
    int       closed;
    pthread_mutex_t mu;
    pthread_cond_t  not_full;
    pthread_cond_t  not_empty;
} htsrv_queue;

int   htsrv_queue_init(htsrv_queue *q, size_t cap);
void  htsrv_queue_destroy(htsrv_queue *q);
int   htsrv_queue_push(htsrv_queue *q, int fd);
int   htsrv_queue_pop (htsrv_queue *q);   /* -1 if closed and empty */
void  htsrv_queue_close(htsrv_queue *q);

/* ----- KV store ----- */

void  htsrv_kv_init(void);
void  htsrv_kv_free(void);
char *htsrv_kv_get(const char *key, size_t *len_out);  /* malloc'd copy */
int   htsrv_kv_put(const char *key, const char *value, size_t len);  /* 1 created, 0 updated, -1 oom */
int   htsrv_kv_del(const char *key);                   /* 1 deleted, 0 absent */
/* Builds a JSON object of all keys. Caller frees. */
char *htsrv_kv_dump_json(size_t *len_out);

/* Build {"key":"k","value":"v"} with proper JSON escaping. Caller frees. */
char *htsrv_kv_single_json(const char *key, const char *value, size_t vlen, size_t *len_out);

/* ----- HTTP types ----- */

typedef struct {
    char *name;
    char *value;
} htsrv_header_t;

typedef struct {
    char            method[16];
    char            path[HTSRV_MAX_URI];
    char            version[16];
    htsrv_header_t  headers[HTSRV_MAX_HEADERS];
    int             n_headers;
    char           *body;
    size_t          body_len;
} htsrv_request_t;

/* Parse "request line + headers" from a buffer. Returns offset of body
 * start (>0) on success, 0 if more bytes needed, -1 on error. */
ssize_t htsrv_parse_request(const char *buf, size_t buflen, htsrv_request_t *req);
const char *htsrv_header(const htsrv_request_t *req, const char *name);

/* ----- worker loop ----- */
void *htsrv_worker(void *arg);

/* ----- server config ----- */
typedef struct {
    int   port;
    const char *bind_addr;     /* "127.0.0.1" by default */
    const char *docroot;
    int   workers;
    int   keep_alive_timeout;  /* seconds */
} htsrv_config_t;

extern htsrv_config_t g_cfg;

#endif
