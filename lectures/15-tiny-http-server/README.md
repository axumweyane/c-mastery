# Lecture 15 — Tiny HTTP Server (blocking → epoll)

## Goal

Write an HTTP/1.0 server from scratch with **two implementations** of
the I/O loop, so you can feel the difference:

1. **`httpd_block`** — classical one-connection-at-a-time blocking
   `accept`/`read`/`write`. Simple, predictable. **Cannot serve a slow
   client without blocking everyone else.**
2. **`httpd_epoll`** — single-threaded, **`epoll`**-based event loop.
   Hundreds of concurrent connections, no threads. The architecture
   nginx and Node.js use.

Both serve static files from a `www/` directory plus a few demo
endpoints:

| Route        | Returns                                                 |
|--------------|---------------------------------------------------------|
| `GET /`      | the file `www/index.html`                               |
| `GET /<path>`| `www/<path>` if it exists and is under `www/`           |
| `GET /time`  | `application/json` with the current time                |
| `GET /slow`  | sleeps 100 ms before responding (to stress the blocking variant) |

## Why HTTP from scratch?

You'll handle:

- Parsing the request line + headers (CR/LF discipline)
- Building the response with `Content-Length`, `Content-Type`, `Date`
- Status codes (200 / 400 / 403 / 404 / 405)
- **Path traversal**: rejecting `..` segments
- MIME-type sniffing by extension

And learn the systems calls:

- `socket(2)` `setsockopt(SO_REUSEADDR)` `bind(2)` `listen(2)` `accept(2)`
- `epoll_create1(2)` `epoll_ctl(2)` `epoll_wait(2)`
- Non-blocking sockets (`fcntl(F_SETFL, O_NONBLOCK)`)

## Recommended viewing

- **Jacob Sorber — "A minimal HTTP server in C"**
  <https://www.youtube.com/watch?v=mFFXuXjVgkU>
- **Beej's Guide to Network Programming** (the classic)
  <https://beej.us/guide/bgnet/>
- **`man 7 epoll`** — short and worth a careful read.

## Files

| File          | Role                                                         |
|---------------|--------------------------------------------------------------|
| `httpd.c`     | blocking server (1 connection at a time)                     |
| `challenge.c` | `epoll` server (single thread, async)                        |
| `www/index.html` | demo content                                              |
| `Makefile`    | strict warnings, ASan, valgrind, asm                         |
| `test.sh`     | server lifecycle, response correctness, concurrency check     |
| `notes.md`    | blocking vs epoll, the lifecycle of a connection             |

## Build / test

```bash
make
./test.sh           # runs everything; spawns servers on random high ports
```

## Manual

```bash
./httpd 8080 www &
curl http://localhost:8080/
curl http://localhost:8080/time
curl http://localhost:8080/../etc/passwd       # -> 403
```
