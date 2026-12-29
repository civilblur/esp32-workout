#!/usr/bin/env bash
# Run the built image and walk the whole API once: setup, pair, push, pull, changes channel (if websocat is there),
# stats, the MCP endpoint, restart, backup, user.
# IMAGE names the image; by default the one docker-build.sh tagged for HEAD.
# Uses only its own container and volume. Prints status lines only, never a token, cookie or pairing code (R48).
set -euo pipefail
server="$(cd "$(dirname "$0")/.." && pwd)"
fixtures="$server/../protocol/fixtures"

image=${IMAGE:-sibyl-workoutd:$(git -C "$server/.." rev-parse --short HEAD)}
name=workoutd-smoke
volume=workoutd-smoke-data
base=http://127.0.0.1:18787
tmp=$(mktemp -d)

cleanup() {
  status=$?
  # The setup token comes from the environment here, so the server's log holds no secret.
  [ "$status" -eq 0 ] || docker logs --tail 30 "$name" 2>&1 || true
  docker rm -f "$name" >/dev/null 2>&1 || true
  docker volume rm "$volume" >/dev/null 2>&1 || true
  rm -rf "$tmp"
}
trap cleanup EXIT

fail() {
  echo "SMOKE FAILED: $*" >&2
  exit 1
}

expect() { # <what> <got> <want>
  [ "$2" = "$3" ] || fail "$1: got '$2', want '$3'"
  echo "ok: $1 = $3"
}

echo "image: $image"

wait_health() {
  for _ in $(seq 1 40); do
    if curl -fsS --max-time 2 "$base/api/v1/health" >/dev/null 2>&1; then
      echo "ok: health"
      return
    fi
    sleep 0.5
  done
  fail "no health within 20 s"
}

api() { # <curl args…>; fails on any non-2xx reply
  curl -fsS --max-time 10 "$@"
}

# Leftovers of a killed earlier run.
docker rm -f "$name" >/dev/null 2>&1 || true
docker volume rm "$volume" >/dev/null 2>&1 || true
docker volume create "$volume" >/dev/null

# A throwaway setup token, handed over through the environment so it is on no command line and in no log.
WORKOUTD_SETUP_TOKEN=$(od -An -N16 -tx1 /dev/urandom | tr -d ' \n')
export WORKOUTD_SETUP_TOKEN
docker run -d --name "$name" --pull=never -p 127.0.0.1:18787:8787 -v "$volume:/data" \
  -e WORKOUTD_SETUP_TOKEN "$image" >/dev/null
wait_health

# The embedded web app, not the placeholder: its root element, its script, and no page under /api.
page=$(api "$base/")
[[ "$page" == *'<div id="root">'* ]] || fail "GET /: no <div id=\"root\">"
echo "ok: GET / is the web app"
script=$(grep -o '/assets/[^"]*\.js' <<<"$page" | head -n 1) || fail "GET /: names no /assets/*.js"
got=$(curl -sS --max-time 10 -o /dev/null -w '%{http_code} %{content_type}' "$base$script")
[[ "$got" =~ ^200\ (text|application)/javascript ]] || fail "GET $script: got '$got'"
echo "ok: the script is served as JavaScript"
got=$(curl -sS --max-time 10 -o /dev/null -w '%{http_code} %{content_type} %header{cache-control}' "$base/sw.js")
[[ "$got" =~ ^200\ (text|application)/javascript\ no-cache$ ]] || fail "GET /sw.js: got '$got'"
echo "ok: the service worker is served as JavaScript, not cached"
got=$(curl -sS --max-time 10 -o "$tmp/nope.json" -w '%{http_code} %{content_type}' "$base/api/v1/nope")
expect "GET /api/v1/nope" "$got $(jq -r .error "$tmp/nope.json")" "404 application/json not_found"

# Request bodies and credentials travel by stdin and 0600 files, not by arguments.
umask 077
user=$(jq -n '{username: "smoke", password: "secret1", setup_token: env.WORKOUTD_SETUP_TOKEN}' |
  api -c "$tmp/cookies" -H 'content-type: application/json' --data-binary @- "$base/api/v1/setup" |
  jq -r .username)
expect "setup user" "$user" smoke

code=$(api -b "$tmp/cookies" -X POST "$base/api/v1/pairing-codes" | jq -r .code)
CODE="$code" jq -n '{code: env.CODE, name: "smoke device"}' |
  api -H 'content-type: application/json' --data-binary @- "$base/api/v1/pair" >"$tmp/pair.json"
printf 'authorization: Bearer %s\n' "$(jq -er .token "$tmp/pair.json")" >"$tmp/device-header"
echo "ok: paired"

api -H @"$tmp/device-header" -H 'content-type: application/json' \
  --data-binary @"$fixtures/push-request.json" "$base/api/v1/sync" >"$tmp/push.json"
expect "push acked_seq" "$(jq -r .acked_seq "$tmp/push.json")" 3
db_id=$(jq -r .db_id "$tmp/push.json")
[[ "$db_id" =~ ^[0-9a-f]{32}$ ]] || fail "push db_id: not 32 lowercase hex"
echo "ok: push db_id is 32 hex"

pulled() {
  api -H @"$tmp/device-header" "$base/api/v1/changes?since=0" | jq -r '.records | length'
}
expect "pulled records" "$(pulled)" 26

pulled_db_id() {
  api -H @"$tmp/device-header" "$base/api/v1/changes?since=0" | jq -r .db_id
}
expect "pull db_id" "$(pulled_db_id)" "$db_id"

# The changes channel says the newest change_no as it opens. websocat takes a header only as an argument, so this
# token, of a throwaway server, is on its command line while it runs.
if command -v websocat >/dev/null 2>&1; then
  # perl's alarm: macOS has no `timeout`.
  message=$(perl -e 'alarm 10; exec @ARGV' websocat -U -n1 \
    "--header=authorization: Bearer $(jq -er .token "$tmp/pair.json")" \
    "ws://${base#http://}/api/v1/stream") || fail "changes channel: no message"
  expect "changes channel message" "$(jq -r '"\(.type) \(.change_no > 0)"' <<<"$message")" "changes true"
else
  echo "note: websocat not found, the changes channel step is skipped"
fi

count=$(api -b "$tmp/cookies" "$base/api/v1/stats/training-days?range=4w&today=2026-12-24" |
  jq -r '.weeks[] | select(.start == "2026-12-21") | .count')
expect "training days in the week of 12-21" "$count" 1

# The MCP endpoint: a token made with the web session (kept in a header file, never on a command line), a modern
# server/discover and tools/list, a legacy initialize; removed, it opens nothing.
api -b "$tmp/cookies" -H 'content-type: application/json' --data '{"name":"smoke"}' \
  "$base/api/v1/mcp-tokens" >"$tmp/mcp-token.json"
jq -r '"authorization: Bearer " + .token' "$tmp/mcp-token.json" >"$tmp/mcp-header"
mcp_id=$(jq -r .id "$tmp/mcp-token.json")
modern_meta='"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}'
mcp() { # <method> <extra headers…>; the body comes on stdin
  local method=$1
  shift
  curl -sS --max-time 10 -H @"$tmp/mcp-header" -H 'content-type: application/json' "$@" \
    --data-binary @- "$base/mcp"
}
discover=$(mcp server/discover -H 'mcp-protocol-version: 2026-07-28' -H 'mcp-method: server/discover' \
  <<<"{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"server/discover\",\"params\":{$modern_meta}}")
expect "mcp server/discover" "$(jq -r '.result.resultType + " " + .result.supportedVersions[0]' <<<"$discover")" \
  "complete 2026-07-28"
tools=$(mcp tools/list -H 'mcp-protocol-version: 2026-07-28' -H 'mcp-method: tools/list' \
  <<<"{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\",\"params\":{$modern_meta}}")
expect "mcp tools" "$(jq -r '.result.tools | length' <<<"$tools")" 12
init=$(mcp initialize <<<'{"jsonrpc":"2.0","id":3,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"smoke","version":"1"}}}')
expect "mcp initialize" "$(jq -r .result.protocolVersion <<<"$init")" 2025-06-18
api -b "$tmp/cookies" -X DELETE "$base/api/v1/mcp-tokens/$mcp_id" >/dev/null
gone=$(mcp ping -o /dev/null -w '%{http_code}' -H 'mcp-protocol-version: 2025-11-25' \
  <<<'{"jsonrpc":"2.0","id":4,"method":"ping"}')
expect "mcp after the token was removed" "$gone" 401

docker restart "$name" >/dev/null
wait_health
expect "pulled records after restart" "$(pulled)" 26
expect "db_id after restart" "$(pulled_db_id)" "$db_id"

docker exec "$name" sh -c 'ls /data/backup/workout-*.db' >/dev/null || fail "no backup in /data/backup"
echo "ok: backup exists"
expect "server uid" "$(docker exec "$name" stat -c %u /proc/1)" 10001

echo "SMOKE OK"
