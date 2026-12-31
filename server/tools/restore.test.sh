#!/usr/bin/env bash
# Tests restore.sh in plain-binary mode: a throwaway server on a free port and a data folder in $TMPDIR. Stops only
# the server it started, by its pid. Writes nothing in the repo.
set -euo pipefail
server="$(cd "$(dirname "$0")/.." && pwd)"
script="$server/tools/restore.sh"
before_status=$(git -C "$server/.." status --porcelain)

(cd "$server" && cargo build --locked --quiet)
bin="$server/target/debug/workoutd"
data=$(mktemp -d "${TMPDIR:-/tmp}/workoutd-restore-test.XXXXXX")
port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
url="http://127.0.0.1:$port"
pid=""

cleanup() {
  [ -n "$pid" ] && kill "$pid" 2>/dev/null && wait "$pid" 2>/dev/null
  rm -rf "$data"
}
trap cleanup EXIT

fail() {
  echo "RESTORE TEST FAILED: $*" >&2
  exit 1
}

start() {
  WORKOUT_DATA_DIR="$data" WORKOUT_LISTEN="127.0.0.1:$port" "$bin" >>"$data.log" 2>&1 &
  pid=$!
  for _ in $(seq 1 600); do
    curl -fsS "$url/api/v1/health" >/dev/null 2>&1 && return 0
    sleep 0.2
  done
  fail "the server did not come up"
}

stop() {
  kill "$pid"
  wait "$pid" 2>/dev/null || true
  pid=""
}

today=$(date -u +%Y-%m-%d)
start
for _ in $(seq 1 300); do
  [ -f "$data/backup/workout-$today.db" ] && break
  sleep 0.2
done
[ -f "$data/backup/workout-$today.db" ] || fail "no backup of today"

list=$("$script" --binary "$bin" --data "$data")
grep -q "workout-$today.db" <<<"$list" || fail "the list does not show today's copy"

set +e
"$script" --binary "$bin" --data "$data" "$today" --yes >/dev/null 2>&1
code=$?
set -e
[ "$code" -eq 1 ] || fail "a restore while the server runs exited $code, not 1"

stop
set +e
out=$("$script" --binary "$bin" --data "$data" "$today" </dev/null 2>&1)
code=$?
set -e
[ "$code" -eq 1 ] || fail "a restore with no answer exited $code, not 1"
grep -q "not restored" <<<"$out" || fail "a restore with no answer did not say not restored"
"$script" --binary "$bin" --data "$data" "$today" --yes >/dev/null || fail "the restore did not exit 0"

start
"$script" --binary "$bin" --data "$data" --url "$url" >/dev/null || fail "the health check through --url failed"

safety=$(find "$data/backup" -maxdepth 1 -name 'workout-before-restore-*.db' -exec basename {} \; | head -1)
[ -n "$safety" ] || fail "no safety copy"
name=${safety#workout-}
name=${name%.db}
"$script" --binary "$bin" --data "$data" --remove "$name" >/dev/null || fail "--remove did not exit 0"
[ ! -e "$data/backup/$safety" ] || fail "the safety copy is still there"

stop
rm -f "$data.log"
[ "$(git -C "$server/.." status --porcelain)" = "$before_status" ] || fail "the repo changed"
echo "restore.sh: ok"
