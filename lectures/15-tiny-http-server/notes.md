# Lecture 15 — Notes

## The blocking-server lifecycle

```
socket()  -> open a TCP socket
setsockopt(SO_REUSEADDR) -> allow rebind after a crash without TIME_WAIT
bind()    -> attach socket to (addr, port)
listen()  -> mark as accept-only
while running:
    accept()  -> block until a connection arrives, returns new fd
    read()    -> blocking, until request headers received
    parse + dispatch
    write()   -> blocking, until response sent
    close(cfd)
```

Each connection completes end-to-end before the next is accepted. This
is why a single slow client (or a single `/slow` endpoint) DOSes the
server.

## The epoll-server lifecycle

```
socket() / bind() / listen()  same as above
fcntl(O_NONBLOCK)              critical -- every fd we'll touch
epoll_create1()
epoll_ctl(EPOLL_CTL_ADD, lfd, EPOLLIN)
while running:
    epoll_wait()               <- THE event loop; blocks once for many fds
    for each ready fd:
        if listening: accept all pending connections
        else if EPOLLIN: read more; if request complete, dispatch
        else if EPOLLOUT: write more; if done, close
```

`epoll_wait` returns "all the fds that are ready right now". We never
block in user code — every read/write returns immediately, possibly
with `EAGAIN`, and we come back through the loop.

## Why our `/slow` doesn't show the difference

Our `/slow` handler calls `nanosleep(100ms)`. That blocks the loop
**inside the dispatch function**. Epoll only helps when the slow part
is I/O the kernel can monitor (a slow socket, a database query waiting
on the network, etc.). A blocking sleep in your handler defeats the
whole purpose.

In production code:
- Use timers (`timerfd_create`) instead of `nanosleep`.
- Defer work to a thread pool.
- Make your handlers non-blocking from end to end.

The lecture's `/slow` exists to make the *blocking-server's* limitation
visible. To make epoll's advantage visible you'd need a different
fixture (e.g. a client that reads the response in 1-byte chunks with
artificial delays — but that's harder to write portably).

## Path traversal defense

Common attack: `GET /../../etc/passwd`. Defenses:

1. **Reject `..` lexically** before resolving. Cheap, catches direct
   probes.
2. **`realpath()` and verify the result starts with docroot.** Catches
   symlinks that escape the docroot.

We do both. Note that **`curl` normalizes `..` segments in the URL
client-side** before sending, so testing this with a vanilla
`curl http://.../../etc/passwd` doesn't actually exercise the server's
defense — the wire request is just `GET /etc/passwd`. To test the
defense properly, URL-encode: `curl 'http://.../%2e%2e/etc/passwd'`.

## SO_REUSEADDR

Without it:
```
$ ./httpd 8080
^C
$ ./httpd 8080
bind: Address already in use
```

This is because the kernel keeps the previous socket in `TIME_WAIT`
state for ~60 seconds. `SO_REUSEADDR` says "I know what I'm doing,
bind anyway". Always set it for dev servers; sometimes you skip it in
production for defense against same-port hijack.

## HTTP/1.0 vs 1.1

We do HTTP/1.0 with `Connection: close` — one request per TCP
connection. HTTP/1.1 added persistent connections (keep-alive), which
amortise the TCP+TLS setup cost across many requests.

To make our epoll server speak 1.1 keep-alive, we'd:
1. Not close the socket on response complete.
2. Reset rbuf and start reading the next request.
3. Add a timeout to close idle keep-alive connections (else they pile up).

Maybe ~50 more lines. Left as the obvious extension.

## Performance ballpark

On modest hardware:

| Server                 | req/s (small static file) |
|------------------------|---------------------------|
| `./httpd` (blocking)   | ~200 (limited by connection serialization) |
| `./httpd_epoll`        | ~30,000                    |
| nginx                  | ~80,000                    |

The gap from us to nginx is mostly:
- HTTP/1.1 keep-alive
- `sendfile(2)` to skip the userspace bounce buffer
- Memory pools instead of per-request `malloc`
- Worker processes pinned to CPUs
- TLS session caching

Each of those is its own lecture. The architecture is the same.
