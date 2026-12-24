#!/usr/bin/env bash
# Runs firmware/tools/device.sh <args> for the current HEAD on the shared test queue, waits for it, and exits with the job's
# exit code (from esp32-commute-simple). The queue builds the commit in a fresh worktree: commit first;
# uncommitted changes are not included.
#   firmware/tools/queue-device.sh build | flash | monitor [seconds] | coredump [elf] | backup | restore [--include-journal] <file> |
#                         journal-init | logs | run <steps…>
# A restore file must be an absolute path (the job runs in another folder). WORKOUT_TEST_BUILD=1 (the test build:
# sdkconfig.test) is passed on into the job's command.
# build and flash print a short summary (tools/summarize_log.py): ok + app partition free, or the compiler errors;
# the full log's path is on the last line. Other actions print their output's last 60 lines.
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"  # firmware/
git_root="$(git -C "$repo_root" rev-parse --show-toplevel)"
test_queue="$HOME/.claude/skills/caw-orchestrator/scripts/test-queue"

if [[ $# -eq 0 ]]; then
  echo "usage: firmware/tools/queue-device.sh build | flash | monitor [seconds] | coredump [elf] | backup | restore [--include-journal] <file> |" \
    "journal-init | logs | run <steps…>" >&2
  exit 2
fi
if [[ -n "$(git -C "$repo_root" status --porcelain --untracked-files=no -- .)" ]]; then
  echo "queue-device.sh: uncommitted changes are not included; the job builds HEAD" >&2
fi

commit="$(git -C "$repo_root" rev-parse HEAD)"
# The port is found here, before queueing (tools/serial_port.sh): a job never waits its turn to fail on a missing one.
port_assignment=""
if [[ "$1" != build ]]; then
  source "$repo_root/tools/serial_port.sh"
  serial_port="$(read_serial_port)" || exit 1
  port_assignment="ESPPORT=$(printf '%q' "$serial_port") "
fi
test_build_assignment=""
if [[ "${WORKOUT_TEST_BUILD:-}" == 1 ]]; then
  test_build_assignment="WORKOUT_TEST_BUILD=1 "
fi
job_command="${port_assignment}${test_build_assignment}ESPBAUD=$(printf '%q' "${ESPBAUD:-460800}") firmware/tools/device.sh$(printf ' %q' "$@")"
job_id="$("$test_queue" enqueue --repo "$git_root" --commit "$commit" --cmd "$job_command" \
  --label "esp32-workout device $1 at ${commit:0:9}")"
echo "queue-device.sh: job $job_id (device $1, ${commit:0:9})" >&2
if [[ "$1" != build && "$1" != flash ]]; then
  exec "$test_queue" wait "$job_id" --tail 60  # monitor, coredump, backup...: the output is the point
fi
set +e
"$test_queue" wait "$job_id" --tail 0 >/dev/null
job_exit=$?
set -e
python3 "$repo_root/tools/summarize_log.py" device "${TEST_QUEUE_DIR:-$HOME/git/.test-queue}/logs/$job_id.log" "$job_exit"
exit "$job_exit"
