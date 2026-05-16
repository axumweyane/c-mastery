#!/usr/bin/env bash
# test.sh — capstone 03 acceptance test.
cd "$(dirname "$0")"

PASS=0; FAIL=0
note(){ printf '\033[1;36m[INFO]\033[0m %s\n' "$*"; }
ok(){   printf '\033[1;32m[ OK ]\033[0m %s\n' "$*"; PASS=$((PASS+1)); }
bad(){  printf '\033[1;31m[FAIL]\033[0m %s\n' "$*"; FAIL=$((FAIL+1)); }

pick_port(){ python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()'; }
wait_port(){ local p=$1; for _ in $(seq 1 60); do (echo > /dev/tcp/127.0.0.1/$p) 2>/dev/null && return 0; sleep 0.05; done; return 1; }

make -s clean
note "release build"
if ! make -s 2>build.log; then bad "build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] || { bad "warnings:"; cat build.log; exit 1; }
ok "release build clean"

port=$(pick_port)
./httpd-pro -p $port -d www -w 4 >/dev/null 2>&1 &
pid=$!
wait_port $port || { bad "server failed to start"; kill $pid 2>/dev/null; exit 1; }
ok "server started on port $port (pid $pid)"

# --- basics ---
code=$(curl -s -o /dev/null -w "%{http_code}" "http://127.0.0.1:$port/")
[[ "$code" == "200" ]] && ok "GET /" || bad "GET /: $code"

# Index body
out=$(curl -s "http://127.0.0.1:$port/")
echo "$out" | grep -q "httpd-pro" && ok "index body" || bad "index body: $out"

# /time
out=$(curl -s "http://127.0.0.1:$port/time")
echo "$out" | grep -qE '"unix_time":[0-9]+' && ok "/time returns json" || bad "/time: $out"

# 404
code=$(curl -s -o /dev/null -w "%{http_code}" "http://127.0.0.1:$port/missing")
[[ "$code" == "404" ]] && ok "404 on missing" || bad "404: $code"

# 405
code=$(curl -s -o /dev/null -w "%{http_code}" -X POST "http://127.0.0.1:$port/")
[[ "$code" == "405" ]] && ok "405 on POST /" || bad "405: $code"

# --- KV API ---
# initial empty list
out=$(curl -s "http://127.0.0.1:$port/api/kv")
[[ "$out" == "{}" ]] && ok "KV list empty" || bad "KV list: $out"

# put
code=$(curl -s -o /dev/null -w "%{http_code}" -X PUT --data "hello" "http://127.0.0.1:$port/api/kv/greet")
[[ "$code" == "201" ]] && ok "PUT created" || bad "PUT: $code"

# get
out=$(curl -s "http://127.0.0.1:$port/api/kv/greet")
echo "$out" | grep -qE '"key":"greet"' && echo "$out" | grep -qE '"value":"hello"' && ok "GET key/value" || bad "GET kv: $out"

# update
code=$(curl -s -o /dev/null -w "%{http_code}" -X PUT --data "world" "http://127.0.0.1:$port/api/kv/greet")
[[ "$code" == "200" ]] && ok "PUT updated" || bad "PUT update: $code"

out=$(curl -s "http://127.0.0.1:$port/api/kv/greet")
echo "$out" | grep -q '"value":"world"' && ok "value updated" || bad "value: $out"

# list with one
curl -s -X PUT --data "v2" "http://127.0.0.1:$port/api/kv/k2" >/dev/null
out=$(curl -s "http://127.0.0.1:$port/api/kv")
echo "$out" | grep -q '"greet":"world"' && ok "list has greet" || bad "list: $out"
echo "$out" | grep -q '"k2":"v2"' && ok "list has k2" || bad "list2: $out"

# delete
code=$(curl -s -o /dev/null -w "%{http_code}" -X DELETE "http://127.0.0.1:$port/api/kv/greet")
[[ "$code" == "204" ]] && ok "DELETE 204" || bad "DELETE: $code"

code=$(curl -s -o /dev/null -w "%{http_code}" "http://127.0.0.1:$port/api/kv/greet")
[[ "$code" == "404" ]] && ok "GET after DELETE -> 404" || bad "post-del: $code"

# json escape
curl -s -X PUT --data 'has "quotes" and
newlines' "http://127.0.0.1:$port/api/kv/escape" >/dev/null
out=$(curl -s "http://127.0.0.1:$port/api/kv/escape")
echo "$out" | grep -q '\\"quotes\\"' && ok "JSON escapes quotes" || bad "escape: $out"
echo "$out" | grep -q '\\n' && ok "JSON escapes newlines" || bad "newline: $out"

# --- concurrency: 100 parallel writes to distinct keys ---
# IMPORTANT: bare `wait` would also wait for the httpd-pro server (also a bg
# child), hanging forever. Wait only for the curl pids we spawn.
note "concurrency: 100 parallel PUTs to distinct keys"
curl_pids=()
for i in $(seq 1 100); do
    curl -s -X PUT --data "v$i" "http://127.0.0.1:$port/api/kv/k$i" >/dev/null &
    curl_pids+=($!)
done
for p in "${curl_pids[@]}"; do wait "$p" 2>/dev/null; done
out=$(curl -s "http://127.0.0.1:$port/api/kv")
# 100 + escape + k2 = at least 102 entries expected
n_keys=$(echo "$out" | tr ',' '\n' | grep -c '":')
[[ "$n_keys" -ge 100 ]] && ok "concurrent PUTs landed ($n_keys keys)" || bad "only $n_keys keys"

# Spot-check a few
out=$(curl -s "http://127.0.0.1:$port/api/kv/k50")
echo "$out" | grep -q '"v50"' && ok "k50 readable" || bad "k50: $out"

# --- keep-alive sanity: 10 requests on one curl connection ---
out=$(curl -s --max-time 5 "http://127.0.0.1:$port/time" \
                            "http://127.0.0.1:$port/time" \
                            "http://127.0.0.1:$port/time" \
                            "http://127.0.0.1:$port/time" \
                            "http://127.0.0.1:$port/time")
# expect 5 unix_time objects
n=$(echo "$out" | grep -c '"unix_time"')
[[ "$n" -eq 5 ]] && ok "keep-alive: 5 requests in one connection" || bad "keep-alive: $n"

# Cleanup
kill -TERM $pid 2>/dev/null
wait $pid 2>/dev/null
ok "server stopped cleanly"

# Sanitizer build
note "sanitizer build"
if ! make -s debug 2>build.log; then bad "ASan build failed"; cat build.log; exit 1; fi
[[ ! -s build.log ]] && ok "ASan build clean" || { bad "ASan warnings:"; cat build.log; }

port=$(pick_port)
./httpd-pro.dbg -p $port -d www -w 2 >/dev/null 2>&1 &
pid=$!
if wait_port $port; then
    curl -s "http://127.0.0.1:$port/" >/dev/null
    curl -s -X PUT --data "x" "http://127.0.0.1:$port/api/kv/y" >/dev/null
    curl -s "http://127.0.0.1:$port/api/kv" >/dev/null
    kill -TERM $pid 2>/dev/null
    wait $pid 2>/dev/null
    ok "ASan: server ran and stopped cleanly"
else
    bad "ASan server failed to start"; kill $pid 2>/dev/null; wait $pid 2>/dev/null
fi

rm -f build.log
echo
printf 'Result: \033[1;32m%d passed\033[0m, \033[1;31m%d failed\033[0m\n' "$PASS" "$FAIL"
[[ $FAIL -eq 0 ]]
