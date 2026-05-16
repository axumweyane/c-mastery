#!/usr/bin/env bash
# test.sh — lecture 15 acceptance test for httpd + httpd_epoll
cd "$(dirname "$0")"

PASS=0; FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

# Find a free high port. Bind a temporary socket and read what we got.
pick_port() {
    python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()'
}

# Wait until a TCP port is accepting connections (max 3 s).
wait_for_port() {
    local port=$1
    for _ in $(seq 1 60); do
        if (echo > /dev/tcp/127.0.0.1/$port) 2>/dev/null; then return 0; fi
        sleep 0.05
    done
    return 1
}

# Start a server in the background and return the pid via stdout.
spawn_server() {
    local bin=$1 port=$2
    "$bin" "$port" www >/dev/null 2>&1 &
    local pid=$!
    wait_for_port "$port" || { kill $pid 2>/dev/null; wait $pid 2>/dev/null; return 1; }
    echo $pid
}

kill_server() {
    local pid=$1
    kill -TERM $pid 2>/dev/null
    wait $pid 2>/dev/null
}

# --- build ---
make -s clean
note "release build"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] || { bad "warnings:"; cat build.log; exit 1; }
ok "release build clean"

# Run the same suite against both binaries.
for variant in httpd httpd_epoll; do
    note "=== variant: $variant ==="

    port=$(pick_port)
    pid=$(spawn_server "./$variant" "$port") || { bad "$variant: failed to start"; continue; }
    ok "$variant started on port $port (pid $pid)"

    # GET /
    out=$(curl -s -o /tmp/_b.$$ -w "%{http_code}" "http://127.0.0.1:$port/")
    [[ "$out" == "200" ]] && ok "$variant: GET / -> 200" || bad "$variant: GET / -> $out"
    grep -q "Hello from tiny" /tmp/_b.$$ && ok "$variant: index.html body" || bad "$variant: index body"

    # GET /time
    out=$(curl -s -o /tmp/_b.$$ -w "%{http_code}" "http://127.0.0.1:$port/time")
    [[ "$out" == "200" ]] && ok "$variant: /time -> 200" || bad "$variant: /time -> $out"
    grep -q '"unix_time":[0-9]' /tmp/_b.$$ && ok "$variant: /time JSON" || bad "$variant: /time body"

    # Content-Type
    curl -s -D /tmp/_h.$$ -o /dev/null "http://127.0.0.1:$port/"
    grep -qi "content-type: text/html" /tmp/_h.$$ && ok "$variant: html Content-Type" || bad "$variant: ct"

    # 404
    code=$(curl -s -o /dev/null -w "%{http_code}" "http://127.0.0.1:$port/nope.html")
    [[ "$code" == "404" ]] && ok "$variant: 404 on missing" || bad "$variant: 404 got $code"

    # 403 / 404 on path traversal
    code=$(curl -s -o /dev/null -w "%{http_code}" "http://127.0.0.1:$port/../etc/passwd")
    [[ "$code" == "403" || "$code" == "404" ]] && ok "$variant: blocks path traversal ($code)" || bad "$variant: traversal got $code"

    # 405 on POST
    code=$(curl -s -o /dev/null -w "%{http_code}" -X POST "http://127.0.0.1:$port/")
    [[ "$code" == "405" ]] && ok "$variant: 405 on POST" || bad "$variant: POST got $code"

    # query string stripped
    out=$(curl -s -o /tmp/_b.$$ -w "%{http_code}" "http://127.0.0.1:$port/?x=1")
    [[ "$out" == "200" ]] && ok "$variant: query string ok" || bad "$variant: query got $out"

    # about.txt mime
    curl -s -D /tmp/_h.$$ -o /dev/null "http://127.0.0.1:$port/about.txt"
    grep -qi "content-type: text/plain" /tmp/_h.$$ && ok "$variant: txt mime" || bad "$variant: txt mime"

    # Concurrent correctness: 10 parallel requests, all must return 200.
    # (Both servers serve /slow serially because the handler does a blocking
    # nanosleep — see notes.md for why the demonstrable difference would need
    # an I/O-bound slow client, not an in-handler sleep.)
    rm -f /tmp/_cc.$$
    for i in 1 2 3 4 5 6 7 8 9 10; do
        ( curl -s -o /dev/null -w "%{http_code}\n" "http://127.0.0.1:$port/" >> /tmp/_cc.$$ ) &
    done
    wait
    n_ok=$(grep -c '^200$' /tmp/_cc.$$ 2>/dev/null || echo 0)
    [[ "$n_ok" -eq 10 ]] && ok "$variant: 10 concurrent / all 200" || bad "$variant: only $n_ok/10 returned 200"
    rm -f /tmp/_cc.$$

    kill_server "$pid"
    ok "$variant stopped"
done

rm -f /tmp/_b.$$ /tmp/_h.$$ build.log

# --- sanitizers: brief smoke test on epoll variant ---
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }

port=$(pick_port)
./httpd_epoll.dbg "$port" www >/dev/null 2>&1 &
pid=$!
if wait_for_port "$port"; then
    code=$(curl -s -o /dev/null -w "%{http_code}" "http://127.0.0.1:$port/")
    [[ "$code" == "200" ]] && ok "ASan epoll serves" || bad "ASan epoll: $code"
    kill -TERM $pid 2>/dev/null
    wait $pid 2>/dev/null
else
    bad "ASan epoll failed to start"; kill $pid 2>/dev/null; wait $pid 2>/dev/null
fi
rm -f build.log

echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
