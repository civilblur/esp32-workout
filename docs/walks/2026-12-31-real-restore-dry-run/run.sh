#!/usr/bin/env bash
# Real-data restore dry run: today's backup copy and the change log of the live volume, copied READ-ONLY, restored by
# the deployed image's own `workoutd --restore` into a throwaway volume, served once by a throwaway container on a free
# port, then compared (compare.py) with the backup copy plus the change log. Everything copied is deleted at the end.
#
# The live volume is mounted in exactly one command, read-only (`:ro`), and only read (tar to stdout). Never compose,
# never the live container, never port 8787, never server/.env. Prints counts and hashes only.
#
# Usage: WORK=<empty 0700 folder> [DAY=YYYY-MM-DD] [IMAGE=sibyl-workoutd:local] run.sh
set -euo pipefail
umask 077
here="$(cd "$(dirname "$0")" && pwd)"
IMAGE=${IMAGE:-sibyl-workoutd:local}
DAY=${DAY:-$(date -u +%Y-%m-%d)}
LIVE_VOLUME=${LIVE_VOLUME:-server_workout-data}  # another volume only for a rehearsal
: "${WORK:?set WORK to an empty 0700 folder}"
vol="real-restore-dry-run-$$"
cid=""
mkdir -p "$WORK"
chmod 700 "$WORK"

cleanup() {
  if [ -n "$cid" ]; then docker stop "$cid" >/dev/null 2>&1 || true; fi
  docker volume rm "$vol" >/dev/null 2>&1 || true
  # The owner's real data: nothing of it stays.
  rm -rf "${WORK:?}/live-copy.tar" "${WORK:?}/out.tar" "${WORK:?}/out"
}
trap cleanup EXIT

live_mount="$LIVE_VOLUME:/live:ro"
case "$live_mount" in *:ro) ;; *) echo "the live volume must be mounted read-only" >&2; exit 1 ;; esac

echo "== 1. read-only copy of backup/workout-$DAY.db and changes/ from $LIVE_VOLUME"
docker run --rm --network none -v "$live_mount" --entrypoint sh "$IMAGE" \
  -c "cd /live && tar -cf - backup/workout-$DAY.db changes" >"$WORK/live-copy.tar"
chmod 600 "$WORK/live-copy.tar"
echo "copied: $(tar -tf "$WORK/live-copy.tar" | grep -c . ) entries, $(wc -c <"$WORK/live-copy.tar" | tr -d ' ') bytes, sha256 $(shasum -a 256 "$WORK/live-copy.tar" | cut -c1-16)"

echo "== 2. into a throwaway volume ($vol)"
docker volume create "$vol" >/dev/null
docker run --rm -i --network none -v "$vol:/data" --entrypoint sh "$IMAGE" -c 'tar -xf - -C /data' <"$WORK/live-copy.tar"

echo "== 3. workoutd --list-backups"
docker run --rm --network none -v "$vol:/data" "$IMAGE" --list-backups

echo "== 4. workoutd --restore $DAY (no live database: the newest log by generation is replayed)"
set +e
docker run --rm --network none -v "$vol:/data" "$IMAGE" --restore "$DAY" | grep -v '^accounts: \|^devices: \|^MCP tokens: '
code=${PIPESTATUS[0]}
set -e
echo "restore exit $code"
[ "$code" -eq 0 ] || exit 1

echo "== 5. a throwaway server on the restored data"
port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
cid=$(docker run -d --rm -p "127.0.0.1:$port:8787" -v "$vol:/data" "$IMAGE")
healthy=0
for _ in $(seq 1 60); do
  if curl -fsS "http://127.0.0.1:$port/api/v1/health" >/dev/null 2>&1; then healthy=1; break; fi
  sleep 1
done
docker logs "$cid" 2>&1 | grep -E '^(backup|change log|database)' || true
docker stop "$cid" >/dev/null
cid=""
echo "server on 127.0.0.1:$port: $([ "$healthy" -eq 1 ] && echo healthy || echo NOT healthy), stopped"
[ "$healthy" -eq 1 ] || exit 1

echo "== 6. compare: restored database vs. the backup copy plus the change log"
docker run --rm --network none -v "$vol:/data:ro" --entrypoint sh "$IMAGE" \
  -c "cd /data && tar -cf - workout.db backup/workout-$DAY.db changes" >"$WORK/out.tar"
chmod 600 "$WORK/out.tar"
mkdir -p "$WORK/out"
tar -xf "$WORK/out.tar" -C "$WORK/out"
find "$WORK/out" -type f -exec chmod 600 {} +
find "$WORK/out" -type d -exec chmod 700 {} +
python3 "$here/compare.py" "$WORK/out/workout.db" "$WORK/out/backup/workout-$DAY.db" "$WORK/out/changes"
echo "RESULT: pass"
