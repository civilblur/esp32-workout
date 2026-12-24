#!/usr/bin/env bash
# Configures, builds and runs the host tests (tests/host) with AddressSanitizer and UndefinedBehaviorSanitizer.
# Exit code = the test run's. Prints doctest's summary line, then the log_dump.py, summarize_log.py and device_run.py
# checks'.
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
build_dir="$repo_root/build/host"
export ASAN_OPTIONS="${ASAN_OPTIONS:-abort_on_error=0:halt_on_error=1:detect_stack_use_after_return=1}"
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}"
job_count="$(sysctl -n hw.ncpu 2>/dev/null || nproc)"

python3 "$repo_root/tools/check_purity.py"  # slice purity (fails before the build)
python3 "$repo_root/tools/check_glyphs.py"  # every copy table character is in the fonts (run tools/make_fonts.sh)
"$repo_root/tools/fetch_deps.sh" doctest cjson
cmake -S "$repo_root/tests/host" -B "$build_dir" -DCMAKE_BUILD_TYPE=Debug \
  -DFETCHCONTENT_BASE_DIR="$repo_root/build/fetchcontent" -DPINNED_DEPS_DIR="$repo_root/build/deps"
cmake --build "$build_dir" --parallel "$job_count"
python3 "$repo_root/tools/check_roles.py"  # the layout system's raw-token check (fails before the tests run)
"$build_dir/host_tests"
# tools/log_dump.py on the event log image the host tests just wrote (the firmware's own bytes).
python3 -I "$repo_root/tools/tests/tools/log_dump_test.py" "$build_dir/logbook_dump_image.bin"
python3 -I "$repo_root/tools/summarize_log.py" check  # the boot summary on its own sample lines
python3 -I "$repo_root/tools/tests/tools/device_run_test.py"  # device runs on a fake port: the Wi-Fi skips, the .env lookup
python3 -I "$repo_root/tools/tests/tools/make_seed_records_test.py"  # the seed generator refuses a bad seed.json
python3 -I "$repo_root/tools/tests/tools/check_roles_test.py"  # the raw-token check catches a raw colour
