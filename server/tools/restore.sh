#!/usr/bin/env bash
# Lists, restores and removes copies of the workout database (server/README.md "Restore").
#
#   server/tools/restore.sh                         list the copies
#   server/tools/restore.sh <copy> [--no-replay] [--accept-partial] [--yes]
#   server/tools/restore.sh --remove <name>         remove a safety copy, a copy before a migration or a damaged folder
#     Docker (default): [--compose-file <file>] [--project <name>]   default server/compose.yaml, service workoutd
#     Plain binary:     --binary <path> --data <dir> [--url <http://host:port>]
#
# Docker: stops the service for a restore and always starts it again. Plain binary: never stops or starts the server
# (the binary refuses while it runs). Exit: the restore's code (0 restored, 1 refused, 2 nothing changed, 3 restored
# with changes left out), or 4 when the server's health did not come back. Writes nothing outside the volume or --data.
set -euo pipefail

usage() {
  sed -n '4,8p' "$0" | sed 's/^# \{0,1\}//' >&2
  exit 1
}

here="$(cd "$(dirname "$0")/.." && pwd)"
compose="$here/compose.yaml"
project=""
binary=""
data=""
url=""
copy=""
remove=""
yes=0
flags=()

while [ $# -gt 0 ]; do
  case "$1" in
    --compose-file) [ $# -ge 2 ] || usage; compose=$2; shift 2 ;;
    --project) [ $# -ge 2 ] || usage; project=$2; shift 2 ;;
    --binary) [ $# -ge 2 ] || usage; binary=$2; shift 2 ;;
    --data) [ $# -ge 2 ] || usage; data=$2; shift 2 ;;
    --url) [ $# -ge 2 ] || usage; url=${2%/}; shift 2 ;;
    --remove) [ $# -ge 2 ] || usage; remove=$2; shift 2 ;;
    --no-replay | --accept-partial) flags+=("$1"); shift ;;
    --yes) yes=1; shift ;;
    -h | --help) usage ;;
    -*) echo "unknown option $1" >&2; usage ;;
    *) [ -z "$copy" ] || usage; copy=$1; shift ;;
  esac
done
if [ -n "$copy" ] && [ -n "$remove" ]; then usage; fi
if [ ${#flags[@]} -gt 0 ] && [ -z "$copy" ]; then usage; fi
if [ -n "$binary" ] || [ -n "$data" ]; then
  [ -n "$binary" ] && [ -n "$data" ] || { echo "plain binary mode needs --binary and --data" >&2; usage; }
  mode=binary
else
  [ -z "$url" ] || { echo "--url is for plain binary mode" >&2; usage; }
  mode=docker
fi

offset=$(date +%z)

# One workoutd command, in the mode chosen.
workoutd() {
  if [ "$mode" = binary ]; then
    WORKOUT_DATA_DIR="$data" WORKOUTD_LOCAL_OFFSET="$offset" "$binary" "$@"
  else
    # -T: no TTY, so --yes works from cron or CI too.
    dc run --rm -T --no-deps -e WORKOUTD_LOCAL_OFFSET="$offset" workoutd "$@"
  fi
}

dc() {
  if [ -n "$project" ]; then
    docker compose -f "$compose" -p "$project" "$@"
  else
    docker compose -f "$compose" "$@"
  fi
}

wait_binary_health() {
  [ -n "$url" ] || return 0
  for _ in $(seq 1 120); do
    if curl -fsS "$url/api/v1/health" >/dev/null 2>&1; then
      echo "the server answers at $url"
      return 0
    fi
    sleep 1
  done
  echo "the server did not answer at $url within 120 s" >&2
  return 4
}

if [ -n "$remove" ]; then
  workoutd --remove-copy "$remove"
  exit $?
fi

if [ -z "$copy" ]; then
  workoutd --list-backups
  if [ "$mode" = binary ]; then wait_binary_health || exit 4; fi
  exit 0
fi

if [ "$yes" -ne 1 ]; then
  workoutd --list-backups | sed -n "1p;/$(printf '%s' "$copy" | sed 's/[][\.*^$/]/\\&/g')/p"
  # stdin closed or not a terminal (no --yes): read fails, and nothing is restored.
  answer=""
  if ! read -r -p "Restore $copy? The server stops for it. [y/N] " answer; then
    echo
    echo "not restored: no answer (give --yes to restore without asking)"
    exit 1
  fi
  case "$answer" in
    y | Y | yes) ;;
    *) echo "not restored"; exit 1 ;;
  esac
fi

if [ "$mode" = binary ]; then
  set +e
  workoutd --restore "$copy" ${flags[@]+"${flags[@]}"}
  code=$?
  set -e
  if [ "$code" -eq 0 ] || [ "$code" -eq 3 ]; then
    echo "start workoutd again"
    wait_binary_health || exit 4
  fi
  exit "$code"
fi

# Docker: stop, check it stopped, restore, always start again.
dc stop workoutd
if [ -n "$(dc ps --status running -q workoutd)" ]; then
  echo "the workoutd service is still running: not restored" >&2
  exit 1
fi
set +e
workoutd --restore "$copy" ${flags[@]+"${flags[@]}"}
code=$?
set -e
since=$(date -u +%Y-%m-%dT%H:%M:%SZ)
dc start workoutd
healthy=0
for _ in $(seq 1 60); do
  if dc exec -T workoutd wget -qO- http://127.0.0.1:8787/api/v1/health >/dev/null 2>&1; then
    healthy=1
    break
  fi
  sleep 1
done
dc logs --since "$since" workoutd || true
if [ "$healthy" -ne 1 ]; then
  echo "the server did not answer within 60 s" >&2
  exit 4
fi
exit "$code"
