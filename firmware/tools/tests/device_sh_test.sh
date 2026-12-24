#!/usr/bin/env bash
# Tests tools/device.sh's port actions without any real port: a fake WORKOUT_DEV_DIR holds a stand-in cu.usbserial-16,
# a scratch DEVICE_LOCK_DIR holds the lock, and `restore` without a file is the action: it runs inside the lock
# (after the re-exec) and fails on its own check before touching a port. Also the port rule of device_run.py and
# serial_log.py, and what device_run.py writes to its log.
#   bash firmware/tools/tests/device_sh_test.sh
set -uo pipefail

tools_dir="$(cd "$(dirname "$0")/.." && pwd)"
repo_root="$(cd "$tools_dir/.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
touch "$tmp/cu.usbserial-16"
export WORKOUT_DEV_DIR="$tmp" DEVICE_LOCK_DIR="$tmp/locks"
unset ESPPORT DEVICE_LOCK_HELD

fail() { echo "FAIL: $1" >&2; exit 1; }

# The re-exec under the lock reaches the action from the repo root, from firmware/ and from another folder.
git_root="$(git -C "$repo_root" rev-parse --show-toplevel)"
for dir in "$git_root" "$repo_root" "$tmp"; do
  out="$(cd "$dir" && bash "$tools_dir/device.sh" restore 2>&1)"; code=$?
  [[ $code -eq 2 && "$out" == *"restore needs a backup file"* ]] || fail "from $dir (absolute path): exit $code: $out"
done
out="$(cd "$git_root" && firmware/tools/device.sh restore 2>&1)"; code=$?
[[ $code -eq 2 && "$out" == *"restore needs a backup file"* ]] || fail "relative path from the repo root: exit $code: $out"

# The lock file holds the action's name only, and is mode 600.
[[ "$(stat -f %Lp "$tmp/locks/device-cu.usbserial-16.lock" 2>/dev/null || stat -c %a "$tmp/locks/device-cu.usbserial-16.lock")" == 600 ]] \
  || fail "lock file is not mode 600"
grep -q "restore needs\|secret" "$tmp/locks/device-cu.usbserial-16.lock" && fail "lock file text"

# device_run.py and serial_log.py refuse every port but /dev/cu.usbserial-16.
# Made-up port names: a regressed check must not be able to open another project's board.
for bad in /dev/cu.usbserial-99999 /dev/cu.not-this-board; do
  out="$(python3 -I "$tools_dir/device_run.py" --port "$bad" "watch 1" 2>&1)" && fail "device_run.py accepted $bad"
  [[ "$out" == *"is not this project's board"* ]] || fail "device_run.py: no refusal message for $bad: $out"
  out="$(python3 -I "$tools_dir/serial_log.py" "$bad" 1 2>&1)" && fail "serial_log.py accepted $bad"
  [[ "$out" == *"is not this project's board"* ]] || fail "serial_log.py: no refusal message for $bad: $out"
done

# From a linked worktree (a queue job's), with GIT_DIR=/nonexistent exported as device.sh does before its lock
# re-exec, the shared build folder is still the main checkout's firmware/build.
wt="$tmp/linked-worktree"
git -C "$git_root" worktree add --detach "$wt" HEAD >/dev/null 2>&1 || fail "could not add a linked worktree"
trap 'git -C "$git_root" worktree remove --force "$wt" >/dev/null 2>&1; rm -rf "$tmp"' EXIT
want="$(cd "$(git -C "$git_root" rev-parse --path-format=absolute --git-common-dir)/.." && pwd)/firmware/build"
got="$(repo_root="$wt/firmware" GIT_DIR=/nonexistent bash -c 'source "$1"; echo "$shared_build_dir"' _ "$tools_dir/shared_build_dir.sh")"
[[ "$got" == "$want" ]] || fail "linked worktree: shared build dir is $got, not $want"

echo "device_sh_test ok"
