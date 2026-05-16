# Capstone 03 — `httpd-pro`: multi-threaded HTTP server

## Goal

A production-leaning HTTP/1.1 server. Builds on Lecture 15's tiny
single-threaded server with:

1. **Worker-thread pool** — `accept`-on-main, dispatch via a bounded
   thread-safe queue.
2. **HTTP/1.1 keep-alive** — multiple requests per TCP connection.
3. **Request parser** that handles `Content-Length`, simple bodies.
4. **REST-ish in-memory JSON KV store** — `/api/kv/<key>` supports
   `GET`, `PUT` (body = value), `DELETE`, plus `GET /api/kv` to list.
5. **Optional TLS** via OpenSSL — auto-detected at make time.
   Disabled by default since `libssl-dev` isn't always present.

## Architecture

```
                   listen socket
                        |
                     accept()                 main thread
                        |
                  +-----+-----+
                  | bounded   |   thread-safe (mutex + cond) queue
                  | conn queue|
                  +-----+-----+
                /     |     |     \
            worker workers workers worker          N threads
                \     |     |     /
                  (each runs:)
                  - read request(s) (keep-alive)
                  - parse + route
                  - write response(s)
                  - close
```

- All shared state (the KV store, the queue) is protected by
  `pthread_mutex_t`.
- Worker count is configurable (`-w N`, default = 4).
- Listen address always 127.0.0.1 in dev. Bind 0.0.0.0 with `-b 0.0.0.0`
  if you really mean it.

## Routes

| Method  | Path                | Body         | Returns                       |
|---------|---------------------|--------------|-------------------------------|
| GET     | `/`                 |              | `www/index.html`              |
| GET     | `/<path>`           |              | static file from `www/`       |
| GET     | `/time`             |              | `{"unix_time": ...}`          |
| GET     | `/api/kv`           |              | `{"key1":"val1", ...}`        |
| GET     | `/api/kv/<k>`       |              | `{"key":"k","value":"v"}` or 404 |
| PUT     | `/api/kv/<k>`       | raw bytes    | 201 created or 200 updated    |
| DELETE  | `/api/kv/<k>`       |              | 204 or 404                    |

## Recommended viewing

- **Beej's Network Programming Guide** — concurrent server patterns
- **Jacob Sorber — "Thread pools in C"**
- **OpenSSL: `man SSL_CTX_new`, `man SSL_accept`**

## Files

```
include/htsrv.h
src/main.c        argv, signals, top-level setup
src/server.c      socket setup, accept loop
src/workqueue.c   bounded MPMC queue (mutex + condvar)
src/worker.c      per-connection request loop
src/http.c        parse / build HTTP
src/route.c       dispatch + KV store
src/tls.c         OpenSSL plumbing (compiled out without HAVE_OPENSSL)
www/index.html
Makefile          auto-detects OpenSSL, threads always on
test.sh           starts server on random port, runs end-to-end checks
notes.md
```

## Build / test

```bash
make                  # plain build (TLS off if libssl-dev not present)
make WITH_TLS=1       # force TLS attempt
./httpd-pro 8080 www  # foreground
./test.sh             # full suite
```
