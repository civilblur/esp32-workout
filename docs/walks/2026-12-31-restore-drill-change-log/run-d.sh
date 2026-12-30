#!/usr/bin/env bash
# Run D of the change-log restore drill: the image, through server/tools/restore.sh in Docker mode.
# Its own compose project (restore-drill), port 127.0.0.1:18798 and volume restore-drill-data, all removed at the end.
# Never the real compose project, volume or port 8787. Builds the image with docker-build.sh unless IMAGE is given.
# Prints status lines only, never a token, cookie or pairing code.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
drill="$repo/docs/walks/2026-12-30-restore-drill/drill.py"
if [ -z "${IMAGE:-}" ]; then
  "$repo/server/tools/docker-build.sh"
  IMAGE="sibyl-workoutd:$(git -C "$repo" rev-parse --short HEAD)"
fi
tmp=$(mktemp -d "${TMPDIR:-/tmp}/restore-drill-d.XXXXXX")
chmod 700 "$tmp"
mkdir -m 700 "$tmp/state"
export DRILL_STATE="$tmp/state"
python3 -c 'import secrets; print(secrets.token_hex(16))' >"$tmp/state/setup_token"
cat >"$tmp/compose.yaml" <<YAML
services:
  workoutd:
    image: $IMAGE
    pull_policy: never
    ports: ["127.0.0.1:18798:8787"]
    environment:
      - WORKOUTD_SETUP_TOKEN
    volumes:
      - drill-data:/data
    restart: unless-stopped
volumes:
  drill-data:
    name: restore-drill-data
YAML
export WORKOUTD_SETUP_TOKEN
WORKOUTD_SETUP_TOKEN=$(cat "$tmp/state/setup_token")
dc() { docker compose -f "$tmp/compose.yaml" -p restore-drill "$@"; }
base=http://127.0.0.1:18798
cleanup() {
  dc down -v >/dev/null 2>&1 || true
  rm -rf "$tmp"
}
trap cleanup EXIT
health() {
  for _ in $(seq 1 120); do
    curl -fsS "$base/api/v1/health" >/dev/null 2>&1 && return 0
    sleep 1
  done
  echo "RUN D: no health" >&2
  exit 1
}
d() { python3 "$drill" "$base" "$@"; }

echo "== image $IMAGE"
dc up -d
health
d setup
d populate
dc restart workoutd
health
d change
d board-sync
d snapshot before-restore
today=$(date -u +%Y-%m-%d)
echo "== restore.sh (Docker mode) $today"
"$repo/server/tools/restore.sh" --compose-file "$tmp/compose.yaml" --project restore-drill "$today" --yes
echo "restore.sh exit $?"
d relogin
d verify-full before-restore
d security-check
d board-sync
d board-view-diff --expect-none
echo "== list after"
"$repo/server/tools/restore.sh" --compose-file "$tmp/compose.yaml" --project restore-drill
echo "RUN D: ok"
