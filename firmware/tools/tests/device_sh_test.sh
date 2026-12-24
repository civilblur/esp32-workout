#!/usr/bin/env bash
# Tests tools/device.sh's port actions without any real port or esptool.py: a fake WORKOUT_DEV_DIR holds a stand-in
# cu.usbserial-16, a scratch DEVICE_LOCK_DIR holds the lock, and a fake ESP-IDF install (WORKOUT_ESP_DIR) puts a fake
# esptool.py on PATH that records what it was asked. Covers the lock re-exec, `restore` and `journal-init`, and the port
# rule of device_run.py and serial_log.py.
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

# This test must never reach a real serial port or the real esptool.py: device.sh sources export.sh, which would put
# the real esptool.py in front of anything on PATH. So it runs on a fake install, with no real tool on PATH.
unset IDF_PATH IDF_TOOLS_PATH IDF_PYTHON_ENV_PATH ESPBAUD
export WORKOUT_ESP_DIR="$tmp/esp"
mkdir -p "$tmp/bin" "$tmp/esp/esp-idf/tools/cmake"
printf 'export PATH="%s:$PATH"\ntouch "%s"\n' "$tmp/bin" "$tmp/export-sourced" > "$tmp/esp/esp-idf/export.sh"
want_idf="$(sed -n 's/^# toolchain-esp-idf \([^ ]*\).*/\1/p' "$tools_dir/deps.txt")"
IFS=. read -r idf_major idf_minor idf_patch <<<"$want_idf"
printf 'set(IDF_VERSION_MAJOR %s)\nset(IDF_VERSION_MINOR %s)\nset(IDF_VERSION_PATCH %s)\n' \
  "$idf_major" "$idf_minor" "$idf_patch" > "$tmp/esp/esp-idf/tools/cmake/version.cmake"
# The fake esptool.py: records its arguments; read_flash writes $FAKE_READ_FILE to the file it was asked for.
cat > "$tmp/bin/esptool.py" <<'FAKE'
#!/bin/bash
echo "$*" >> "$FAKE_ESPTOOL_RECORD"
args=("$@")
for ((i = 0; i < ${#args[@]}; i++)); do
  case "${args[i]}" in
    read_flash)
      [[ -z "${FAKE_READ_FAILS:-}" ]] || exit 1
      cp "$FAKE_READ_FILE" "${args[i + 3]}"
      ;;
    write_flash)
      for ((j = i + 1; j + 1 < ${#args[@]}; j += 2)); do
        echo "wrote ${args[j]} $(wc -c < "${args[j + 1]}" | tr -d ' ') $(head -c 1 "${args[j + 1]}")" >> "$FAKE_ESPTOOL_RECORD.writes"
      done
      ;;
  esac
done
FAKE
chmod +x "$tmp/bin/esptool.py"
export PATH="$tmp/bin:/usr/bin:/bin" FAKE_ESPTOOL_RECORD="$tmp/esptool.args"
# The guard, before device.sh runs at all.
found="$(bash -c '. "$1" >/dev/null; command -v esptool.py' _ "$tmp/esp/esp-idf/export.sh")"
[[ "$found" == "$tmp/bin/esptool.py" ]] || fail "esptool.py resolves to '$found', outside the test's folder; nothing was run"

# The guard above checks the fake export.sh; this checks that it is the one device.sh sources, on a call that cannot
# write (restore without a file).
rm -f "$tmp/export-sourced"
bash "$tools_dir/device.sh" restore >/dev/null 2>&1
[[ -f "$tmp/export-sourced" ]] || fail "device.sh did not source the test's export.sh; no case was run"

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

# restore and journal-init, against the fake esptool.py.
record="$FAKE_ESPTOOL_RECORD"
run_device() {  # sets out and code; a fresh record
  rm -f "$record" "$record.writes"
  out="$(bash "$tools_dir/device.sh" "$@" 2>&1)"; code=$?
}
assert_untouched() { grep -qE 'write_flash|erase' "$record" 2>/dev/null && fail "$1: flash was written or erased: $(cat "$record")"; true; }
count_in_record() { grep -c -- "$1" "$record"; }

# A 16 MB backup whose pieces start with a letter that says where they came from.
backup="$tmp/backup.bin"
dd if=/dev/zero of="$backup" bs=65536 count=256 2>/dev/null
printf 'A' | dd of="$backup" bs=1 seek=0 conv=notrunc 2>/dev/null
printf 'J' | dd of="$backup" bs=1 seek=$((0xb00000)) conv=notrunc 2>/dev/null
printf 'L' | dd of="$backup" bs=1 seek=$((0xf00000)) conv=notrunc 2>/dev/null

run_device restore "$backup"
[[ $code -eq 0 ]] || fail "restore: exit $code: $out"
[[ "$(count_in_record write_flash)" == 2 ]] || fail "restore: not two write_flash calls: $(cat "$record")"
# Everything before the journal (11 MB) and everything after it (1 MB), so no range overlaps 0xb00000-0xefffff.
want=$'wrote 0x0 11534336 A\nwrote 0xf00000 1048576 L'
[[ "$(cat "$record.writes")" == "$want" ]] || fail "restore: wrote $(cat "$record.writes")"
grep -q -- "--port /dev/cu.usbserial-16 " "$record" || fail "restore: port: $(cat "$record")"

run_device restore --include-journal "$backup"
[[ $code -eq 0 ]] || fail "restore --include-journal: exit $code: $out"
[[ "$(count_in_record write_flash)" == 1 && "$(cat "$record.writes")" == "wrote 0 16777216 A" ]] \
  || fail "restore --include-journal: $(cat "$record")"

run_device restore --include-journal
[[ $code -eq 2 && "$out" == *"restore needs a backup file"* ]] || fail "restore --include-journal, no file: $code: $out"
assert_untouched "restore --include-journal, no file"

# A file that is not a whole flash cannot be cut around the journal.
head -c 4096 "$backup" > "$tmp/short.bin"
run_device restore "$tmp/short.bin"
[[ $code -eq 2 && "$out" == *"not a 16 MB backup"* ]] || fail "restore of a short file: $code: $out"
assert_untouched "restore of a short file"

blank="$tmp/blank.bin"
head -c 8192 /dev/zero | LC_ALL=C tr '\0' '\377' > "$blank"
[[ "$(wc -c < "$blank" | tr -d ' ')" == 8192 ]] || fail "blank file size"

# The LittleFS magic at byte 8 of block 0, and of block 1.
for at in 8 4104; do
  cp "$blank" "$tmp/journal.bin"
  printf 'littlefs' | dd of="$tmp/journal.bin" bs=1 seek="$at" conv=notrunc 2>/dev/null
  FAKE_READ_FILE="$tmp/journal.bin" run_device journal-init
  [[ $code -eq 1 && "$out" == *"the journal partition holds a journal"* ]] || fail "journal-init, journal at $at: $code: $out"
  grep -q "read_flash 0xb00000 0x2000" "$record" || fail "journal-init: did not read the journal: $(cat "$record")"
  assert_untouched "journal-init on a journal"
done

FAKE_READ_FILE="$blank" run_device journal-init
[[ $code -eq 0 ]] || fail "journal-init on a blank partition: $code: $out"
grep -q "erase_region 0xb00000 0x400000$" "$record" || fail "journal-init: no erase of the journal: $(cat "$record")"
[[ "$(count_in_record erase)" == 1 ]] || fail "journal-init: more than one erase: $(cat "$record")"
assert_no_write() { grep -q write_flash "$record" && fail "journal-init wrote"; true; }
assert_no_write

# A failed or short read proves nothing: nothing is erased.
FAKE_READ_FILE="$blank" FAKE_READ_FAILS=1 run_device journal-init
[[ $code -ne 0 ]] || fail "journal-init with a failed read: exit 0"
assert_untouched "journal-init with a failed read"
head -c 100 "$blank" > "$tmp/part.bin"
FAKE_READ_FILE="$tmp/part.bin" run_device journal-init
[[ $code -ne 0 ]] || fail "journal-init with a short read: exit 0"
assert_untouched "journal-init with a short read"

# From a linked worktree (a queue job's), with GIT_DIR=/nonexistent exported as device.sh does before its lock
# re-exec, the shared build folder is still the main checkout's firmware/build.
wt="$tmp/linked-worktree"
git -C "$git_root" worktree add --detach "$wt" HEAD >/dev/null 2>&1 || fail "could not add a linked worktree"
trap 'git -C "$git_root" worktree remove --force "$wt" >/dev/null 2>&1; rm -rf "$tmp"' EXIT
want="$(cd "$(git -C "$git_root" rev-parse --path-format=absolute --git-common-dir)/.." && pwd)/firmware/build"
got="$(repo_root="$wt/firmware" GIT_DIR=/nonexistent bash -c 'source "$1"; echo "$shared_build_dir"' _ "$tools_dir/shared_build_dir.sh")"
[[ "$got" == "$want" ]] || fail "linked worktree: shared build dir is $got, not $want"

echo "device_sh_test ok"
