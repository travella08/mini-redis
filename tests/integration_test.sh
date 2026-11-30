#!/usr/bin/env bash
set -u

SERVER="$1"
PORT=$(( 20000 + RANDOM % 20000 ))
FAILED=0

"$SERVER" "$PORT" >/dev/null 2>&1 &
SERVER_PID=$!
trap 'kill $SERVER_PID 2>/dev/null' EXIT

for _ in $(seq 1 50); do
    redis-cli -p "$PORT" PING >/dev/null 2>&1 && break
    sleep 0.1
done

check() {
    local expected="$1"; shift
    local actual
    actual=$(redis-cli -p "$PORT" "$@" 2>&1)
    if [ "$actual" == "$expected" ]; then
        echo "ok:   $*"
    else
        echo "FAIL: $*  (expected '$expected', got '$actual')"
        FAILED=1
    fi
}

check "PONG"  PING
check "hello" ECHO hello
check "OK"    SET name tanav
check "tanav" GET name
check "1"     EXISTS name
check "1"     DEL name
check ""      GET name
check "OK"    SET "key with spaces" "value with spaces"
check "value with spaces" GET "key with spaces"
check "ERR unknown command 'FLY'" FLY

replies=$(for i in $(seq 1 1000); do printf 'SET k%s v%s\r\n' "$i" "$i"; done | redis-cli -p "$PORT" --pipe 2>&1)
if echo "$replies" | grep -q "errors: 0, replies: 1000"; then
    echo "ok:   pipelined 1000 SETs"
else
    echo "FAIL: pipelined 1000 SETs ($replies)"
    FAILED=1
fi
check "v1000" GET k1000

exec 3<>/dev/tcp/127.0.0.1/"$PORT"
check "OK" SET shared 42
printf 'GET shared\r\n' >&3
read -r -t 2 line1 <&3
read -r -t 2 line2 <&3
exec 3>&-
if [ "${line2%$'\r'}" == "42" ]; then
    echo "ok:   second client sees data from the first"
else
    echo "FAIL: second client (got '$line1' '$line2')"
    FAILED=1
fi

exit $FAILED
