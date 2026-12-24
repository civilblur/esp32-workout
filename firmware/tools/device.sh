#!/usr/bin/env bash
# Device build, flash, serial log and whole-flash backup/restore (from esp32-commute-simple's tools/device.sh).
# Run it directly (owner, 2026-12-07); port actions hold the port's lock (tools/device_lock.py).
#   firmware/tools/device.sh build              idf.py build, then idf.py size (the app partition's free space)
#   firmware/tools/device.sh flash              idf.py flash (builds first)
#   firmware/tools/device.sh monitor [seconds]  serial log: idf.py monitor in a terminal; else resets the board and prints the
#                                      log for <seconds> (default 30), as in a queue job (tools/serial_log.py)
#   firmware/tools/device.sh coredump [elf]     reads the crash dump from the coredump partition and prints the crashed task
#                                      and its backtrace; decoded with the ELF of the last flash unless [elf] names one
#   firmware/tools/device.sh backup             whole 16 MB flash → <main checkout>/firmware/build/device-backup/flash-<date>.bin
#   firmware/tools/device.sh restore <file>     writes a 16 MB backup back, leaving the `journal` partition as it is
#   firmware/tools/device.sh restore --include-journal <file>
#                                      writes the whole file from 0: the journal too is replaced by the backup's
#   firmware/tools/device.sh journal-init       once per board: erases the `journal` partition, only when it holds no
#                                      journal (no LittleFS), so the firmware can format it
#   firmware/tools/device.sh logs               reads the 1 MB `log` partition (the event log) and prints it, oldest first
#                                      (tools/log_dump.py); the image stays in <main checkout>/firmware/build/device-logs/
#   firmware/tools/device.sh run <steps…>       one serial session of steps (tools/device_run.py): serial commands such as
#                                      "tap-text Svenska", and `watch <s>`, `wifi-wait <s>`, `watch-net <s>`
# build and flash keep the ELF, map and image in <main checkout>/firmware/build/device-out/ (flash also flashed.elf).
# WORKOUT_TEST_BUILD=1: build and flash the test build (sdkconfig.defaults plus sdkconfig.test: the test serial
# commands), in its own build folder (build/device-test/) with its own generated sdkconfig there, so it never mixes
# with the normal build's.
#
# ESP-IDF: the pinned release (tools/deps.txt, toolchain-esp-idf) from this repo's own install (the main checkout's
# git-ignored firmware/build/esp/, so a queue job's fresh worktree finds it too); no Python bytecode is written there.
# WORKOUT_ESP_DIR names another install (a folder holding esp-idf/ and tools/). idf.py builds in build/idf/, so
# `idf.py fullclean` never deletes build/esp, build/deps or build/fonts.
# The serial port: only /dev/cu.usbserial-16 (tools/serial_port.sh); build needs none.
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
# The script's own absolute path, before any cd: the lock re-executes it.
script_path="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"
source "$repo_root/tools/shared_build_dir.sh"
esp_dir="${WORKOUT_ESP_DIR:-$shared_build_dir/esp}"

export IDF_PATH="$esp_dir/esp-idf"
export IDF_TOOLS_PATH="$esp_dir/tools"
export IDF_COMPONENT_CACHE_PATH="$shared_build_dir/esp-component-cache"  # shared by every worktree of this repo
# Never write into the install. No Python bytecode, no submodule check, no optional git locks.
# ESP-IDF's configure runs `git describe --dirty` in esp-idf/ (its IDF_VER), which makes an index lock there; GIT_DIR
# pointing nowhere stops it (IDF_VER is then empty). Our own git calls below clear it with `env -u GIT_DIR`.
export PYTHONDONTWRITEBYTECODE=1 GIT_OPTIONAL_LOCKS=0 IDF_SKIP_CHECK_SUBMODULES=1 GIT_DIR=/nonexistent
source "$repo_root/tools/serial_port.sh"
if [[ "${1:-}" != build ]]; then
  ESPPORT="$(read_serial_port)" || exit 1
  export ESPPORT
fi
# The Python environment install.sh made, whichever python3 is first on this shell's PATH (the queue runner's may
# be another version than the one the tools were installed with).
python_env_path="$(ls -d "$IDF_TOOLS_PATH"/python_env/idf5.5_py*_env 2>/dev/null | head -n 1 || true)"
if [[ -n "$python_env_path" ]]; then
  export IDF_PYTHON_ENV_PATH="$python_env_path"
fi

show_usage() {
  echo "usage: firmware/tools/device.sh build | flash | monitor [seconds] | coredump [elf] | backup | restore [--include-journal] <file> |" \
    "journal-init | logs | run <steps…>" >&2
}

if [[ ! -f "$IDF_PATH/export.sh" ]]; then
  echo "device.sh: ESP-IDF not found at $IDF_PATH (docs/DEVELOPMENT.md, \"Device\")" >&2
  exit 2
fi
# The pinned release, read from the install's own version file.
want_idf="$(sed -n 's/^# toolchain-esp-idf \([^ ]*\).*/\1/p' "$repo_root/tools/deps.txt")"
have_idf="$(sed -En 's/^set\(IDF_VERSION_(MAJOR|MINOR|PATCH) ([0-9]+)\)/\2/p' "$IDF_PATH/tools/cmake/version.cmake" |
  paste -sd. -)"
if [[ -z "$want_idf" || "$have_idf" != "$want_idf" ]]; then
  echo "device.sh: ESP-IDF at $IDF_PATH is '$have_idf', tools/deps.txt pins '$want_idf'" >&2
  exit 2
fi
# shellcheck source=/dev/null
. "$IDF_PATH/export.sh" >/dev/null
cd "$repo_root"

out_dir="$shared_build_dir/device-out"
# The normal build: build/idf/ and the generated sdkconfig in firmware/. The test build: its own folder and sdkconfig.
build_dir=build/idf
sdkconfig_path=sdkconfig
idf_build_args=(-B "$build_dir")
if [[ "${WORKOUT_TEST_BUILD:-}" == 1 ]]; then
  build_dir=build/device-test
  sdkconfig_path="$build_dir/sdkconfig"
  idf_build_args=(-B "$build_dir" -D SDKCONFIG="$sdkconfig_path" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.test")
  echo "device.sh: the test build (sdkconfig.test: test serial commands on), in $build_dir"
fi

# The queue removes its worktree after the job: keep what is needed to look at, commit, or decode a crash with.
keep_build_outputs() {
  mkdir -p "$out_dir"
  cp dependencies.lock "$build_dir/sibyl_os.map" "$build_dir/sibyl_os.bin" \
    "$build_dir/sibyl_os.elf" "$out_dir/"
  cp "$sdkconfig_path" "$out_dir/sdkconfig"
  echo "device.sh: dependencies.lock, sdkconfig, map, image and ELF copied to $out_dir"
}

# Every action that uses the serial port holds the port's lock (tools/device_lock.py), so two flashes, or a flash and
# a log read, never overlap.
if [[ "${1:-}" != build && -z "${DEVICE_LOCK_HELD:-}" ]]; then
  exec python3 "$repo_root/tools/device_lock.py" "$ESPPORT" "device.sh ${1:-}" -- env DEVICE_LOCK_HELD=1 "$script_path" "$@"
fi

# Sets journal_offset and journal_size from partitions.csv.
read_journal_partition() {
  read -r journal_offset journal_size < <(awk -F, '$1 ~ /^journal *$/ { gsub(/ /, ""); print $4, $5 }' partitions.csv)
  if [[ -z "${journal_offset:-}" || -z "${journal_size:-}" ]]; then
    echo "device.sh: no journal partition in partitions.csv" >&2
    exit 2
  fi
}

run_esptool() {
  esptool.py --chip esp32s3 --port "$ESPPORT" -b "${ESPBAUD:-460800}" "$@"
}

case "${1:-}" in
  build)
    python3 tools/boot_version.py build "$out_dir/version.json"  # the last flashed version, unchanged
    idf.py ${idf_build_args[@]+"${idf_build_args[@]}"} build
    idf.py ${idf_build_args[@]+"${idf_build_args[@]}"} size
    keep_build_outputs
    if ! env -u GIT_DIR git diff --quiet -- dependencies.lock 2>/dev/null || ! env -u GIT_DIR git ls-files --error-unmatch dependencies.lock >/dev/null 2>&1; then
      echo "device.sh: dependencies.lock changed; commit $out_dir/dependencies.lock"
    fi
    ;;
  flash)
    python3 tools/boot_version.py flash "$out_dir/version.json"  # the next version, into the boot screen's header
    idf.py ${idf_build_args[@]+"${idf_build_args[@]}"} -p "$ESPPORT" flash
    python3 tools/boot_version.py commit "$out_dir/version.json"  # only after a successful flash (set -e)
    keep_build_outputs
    cp "$build_dir/sibyl_os.elf" "$out_dir/flashed.elf"  # what is on the board now, for coredump
    ;;
  coredump)
    elf_path="${2:-$out_dir/flashed.elf}"
    if [[ ! -f "$elf_path" ]]; then
      echo "device.sh: no ELF at $elf_path (flash through tools/queue-device.sh flash first, or name the ELF)" >&2
      exit 2
    fi
    # Reads only the 128 KB coredump partition; retried because some USB-serial links drop bytes on reads.
    for attempt in 1 2 3; do
      if esp-coredump --chip esp32s3 --port "$ESPPORT" --baud "${ESPBAUD:-460800}" info_corefile "$elf_path"; then
        exit 0
      fi
      echo "coredump: read failed (attempt $attempt)" >&2
    done
    exit 1
    ;;
  monitor)
    if [[ -t 0 ]]; then
      idf.py -p "$ESPPORT" monitor
    else
      python -I tools/serial_log.py "$ESPPORT" "${2:-30}" reset
    fi
    ;;
  backup)
    backup_dir="$shared_build_dir/device-backup"
    mkdir -p "$backup_dir"
    backup_path="$backup_dir/flash-$(date '+%Y%m%d-%H%M%S').bin"
    # Read in 256 KB pieces, retrying each: some USB-serial links drop bytes on long reads ("Corrupt data").
    # Resume an interrupted backup: reuse the newest unfinished pieces folder.
    piece_dir="$(ls -dt "$backup_dir"/pieces.* 2>/dev/null | head -1 || true)"
    [[ -n "$piece_dir" ]] || piece_dir="$(mktemp -d "$backup_dir/pieces.XXXXXX")"
    piece_size=$((0x40000))
    for ((offset = 0; offset < 0x1000000; offset += piece_size)); do
      piece="$piece_dir/$(printf '%08x' "$offset").bin"
      if [[ -f "$piece" && $(wc -c < "$piece") -eq $piece_size ]]; then continue; fi
      for attempt in 1 2 3 4 5 6; do
        if esptool.py --chip esp32s3 --port "$ESPPORT" -b "${ESPBAUD:-460800}" read_flash "$offset" "$piece_size" "$piece" >/dev/null 2>&1; then
          break
        fi
        echo "backup: piece at 0x$(printf '%x' "$offset") failed (attempt $attempt), retrying" >&2
        if [[ $attempt -eq 6 ]]; then echo "backup: giving up at 0x$(printf '%x' "$offset")" >&2; exit 1; fi
      done
      echo "backup: 0x$(printf '%06x' $((offset + piece_size))) of 0x1000000"
    done
    cat "$piece_dir"/*.bin > "$backup_path"
    rm -r "$piece_dir"
    echo "backup: $backup_path ($(wc -c < "$backup_path" | tr -d ' ') bytes)"
    ;;
  logs)
    # The `log` partition's offset and size from partitions.csv; read in 256 KB pieces with retries, as backup does.
    read -r log_offset log_size < <(awk -F, '$1 ~ /^log *$/ { gsub(/ /, ""); print $4, $5 }' partitions.csv)
    if [[ -z "${log_offset:-}" || -z "${log_size:-}" ]]; then
      echo "device.sh: no log partition in partitions.csv" >&2
      exit 2
    fi
    logs_dir="$shared_build_dir/device-logs"
    mkdir -p "$logs_dir"
    image_path="$logs_dir/log-$(date '+%Y%m%d-%H%M%S').bin"
    piece_dir="$(mktemp -d "$logs_dir/pieces.XXXXXX")"
    piece_size=$((0x40000))
    for ((offset = log_offset; offset < log_offset + log_size; offset += piece_size)); do
      piece="$piece_dir/$(printf '%08x' "$offset").bin"
      for attempt in 1 2 3 4 5 6; do
        if esptool.py --chip esp32s3 --port "$ESPPORT" -b "${ESPBAUD:-460800}" read_flash "$offset" "$piece_size" "$piece" >/dev/null 2>&1; then
          break
        fi
        echo "logs: piece at 0x$(printf '%x' "$offset") failed (attempt $attempt), retrying" >&2
        if [[ $attempt -eq 6 ]]; then echo "logs: giving up at 0x$(printf '%x' "$offset")" >&2; exit 1; fi
      done
    done
    cat "$piece_dir"/*.bin > "$image_path"
    rm -r "$piece_dir"
    echo "logs: $image_path"
    python3 -I tools/log_dump.py "$image_path"
    ;;
  run)
    shift
    python -I tools/device_run.py --port "$ESPPORT" "$@"
    ;;
  restore)
    include_journal=0
    backup_file="${2:-}"
    if [[ "$backup_file" == --include-journal ]]; then
      include_journal=1
      backup_file="${3:-}"
    fi
    if [[ -z "$backup_file" || ! -f "$backup_file" ]]; then
      echo "device.sh: restore needs a backup file" >&2
      show_usage
      exit 2
    fi
    if [[ $include_journal -eq 1 ]]; then
      run_esptool write_flash 0 "$backup_file"
    else
      # The journal's logged sets are newer than any backup: write what lies before it and what lies after it.
      read_journal_partition
      file_size=$(($(wc -c < "$backup_file")))
      if [[ $file_size -ne $((0x1000000)) ]]; then
        echo "device.sh: $backup_file is not a 16 MB backup ($file_size bytes)" >&2
        exit 2
      fi
      piece_dir="$(mktemp -d)"
      trap 'rm -rf "$piece_dir"' EXIT
      journal_end=$((journal_offset + journal_size))
      head -c $((journal_offset)) "$backup_file" > "$piece_dir/before.bin"
      tail -c +$((journal_end + 1)) "$backup_file" > "$piece_dir/after.bin"
      run_esptool write_flash 0x0 "$piece_dir/before.bin"
      run_esptool write_flash "$(printf '0x%x' "$journal_end")" "$piece_dir/after.bin"
      echo "restore: the journal partition was left as it is (restore --include-journal writes it too)"
    fi
    ;;
  journal-init)
    read_journal_partition
    piece_dir="$(mktemp -d)"
    trap 'rm -rf "$piece_dir"' EXIT
    # LittleFS keeps its superblock, with the magic "littlefs", in the first two 4 KB blocks. no_reset: the board stays
    # in the bootloader, so nothing writes between this check and the erase.
    run_esptool --after no_reset read_flash "$journal_offset" 0x2000 "$piece_dir/head.bin"
    if [[ $(($(wc -c < "$piece_dir/head.bin"))) -ne $((0x2000)) ]]; then
      echo "journal-init: the read came back short; nothing erased" >&2
      exit 1
    fi
    if LC_ALL=C grep -a -q littlefs "$piece_dir/head.bin"; then
      echo "journal-init: the journal partition holds a journal; nothing erased" >&2
      exit 1
    fi
    run_esptool erase_region "$journal_offset" "$journal_size"
    ;;
  *)
    show_usage
    exit 2
    ;;
esac
