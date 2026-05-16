# Capstone 03 — Notes

## Architecture: accept-on-main + worker pool

```
 main thread             worker threads (N)
─────────────────       ─────────────────
 listen()
 loop {
   fd = accept()
   queue.push(fd)  →    fd = queue.pop()
 }                       serve_conn(fd)
                         close(fd)
```

The **bounded** queue is the key. If it had no upper limit, a burst of
connections would grow it unboundedly and OOM the server. With a bound,
`push()` blocks when full — which propagates back to `accept()`, which
makes the kernel queue new SYNs into the listen backlog. Once the
backlog overflows, the kernel rejects new connections at the TCP level
(RST). That's correct backpressure — the alternative is the OOM killer.

`pthread_mutex_t` + two `pthread_cond_t` (not-full, not-empty) is the
classic bounded MPMC queue. Producers wait on not-full; consumers wait
on not-empty.

## Why not one-thread-per-connection?

The C10K rule of thumb: a thread per connection is fine until you have
~1000 concurrent. Beyond that:
- Each thread costs 8 MB of stack by default (32 MB before tweaks).
- Context-switch cost dominates.
- TLB pressure on the kernel.

Worker pool + queue: O(workers) threads, O(connections) sockets.
N=4 workers easily handle 10,000+ idle keep-alive connections.

For really high scale (>100k conns), the right answer is one of:
- **One thread per CPU core + epoll** (nginx, node.js single-process)
- **SO_REUSEPORT + N processes**, each with its own listen socket
  (modern nginx with worker_processes > 1)

This capstone's design — accept-on-main + N workers — is a fine middle
ground for ~1k-10k concurrent connections.

## HTTP/1.1 keep-alive

The two-line difference from the lecture 15 server:

```c
const char *conn = htsrv_header(&req, "Connection");
int ka = 1;
if (strcmp(req.version, "HTTP/1.0") == 0) ka = 0;
if (conn && strcasecmp(conn, "close") == 0) ka = 0;
```

If keep-alive: don't close, loop back for the next request. The
request buffer remembers any bytes that arrived after the body
(pipelined request — the next one is already half-buffered).

`setsockopt(SO_RCVTIMEO)` of 5s ensures idle connections close
eventually. Without it, a sleeping client could pin a worker forever.

## JSON escaping is non-optional

If a client PUTs a value containing `"` or `\n` and the GET endpoint
splats it raw:

```
{"key":"escape","value":"has "quotes" and
newlines"}
```

This is not valid JSON. Any client tries to `JSON.parse` it and
crashes. Worse, the `"quotes"` could close a string and inject
attacker-controlled fields:

```
PUT /api/kv/x with body: foo","admin":true,"x":"
GET /api/kv/x -> {"key":"x","value":"foo","admin":true,"x":""}
```

Our `json_escape_into` handles `"`, `\\`, `\n`, `\r`, `\t`, and uses
`\u00XX` for other control bytes. Bytes ≥0x80 are passed through —
they're valid UTF-8 continuation. This is enough for ASCII keys + any
byte-string values.

## What's missing for "production" use

- **HTTPS / TLS**: hooks present (`tls.c` plumbing optional), but
  needs a cert. Auto-generating with `openssl req -x509 ...` and
  wiring `SSL_CTX` is straightforward; we left it as an exercise on
  systems without `libssl-dev`.
- **Logging**: currently nothing structured. Real servers log per
  request (method, path, status, bytes, elapsed) for ops.
- **`sendfile(2)`** for static files: avoids the userspace bounce buffer.
- **Compression**: gzip middleware. About 50 LOC with zlib.
- **Authentication**: we don't even handle the Authorization header.
- **Rate limiting**: a simple token-bucket per IP would prevent abuse.
- **HTTP/2**: a different beast entirely (binary framing,
  multiplexing). Worth a separate project.

Each of these is one or two days of work to slot in. The architecture
won't need to change.

## The `pthread_mutex_t` allocator gotcha

The KV store uses a single global mutex. For a busy server, contention
on it becomes the bottleneck before CPU. Better: **per-bucket lock**
(stripe lock), or a concurrent hash map (`folly::ConcurrentHashMap`
or, in C, a Read-Copy-Update structure).

For our toy KV store at ~256 entries, one mutex is fine.

## Test caveats

`test.sh` uses `curl --data ... -X PUT`. Note: without `-X PUT`,
`--data` defaults to `POST`. We override with `-X PUT`. If you're
extending the test, **always pass `-X METHOD` explicitly** when you
need a non-default method — curl's default-overriding behavior is
subtle.

100 parallel PUTs land reliably because:
- Listen backlog is 128 (more than our 100).
- Queue cap is 128 (more than our 100, so accept never blocks).
- 4 workers drain in parallel.
- Each PUT is a few ms (one mutex lock + memcpy + write).

Total elapsed: ~50ms on this box.
