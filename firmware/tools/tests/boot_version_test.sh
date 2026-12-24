#!/usr/bin/env bash
# Tests tools/boot_version.py on a temp tree (BOOT_VERSION_ROOT): the version counts slices (components/* folders with a
# CMakeLists.txt) and source files (.cpp, .h).
#   bash firmware/tools/tests/boot_version_test.sh
set -uo pipefail

tools_dir="$(cd "$(dirname "$0")/.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
export BOOT_VERSION_ROOT="$tmp/tree"
state="$tmp/out/version.json"
inc="$BOOT_VERSION_ROOT/components/ui_kit/src/ui/boot_version.inc"
mkdir -p "$BOOT_VERSION_ROOT/components/a/src" "$BOOT_VERSION_ROOT/components/ui_kit/src/ui" "$BOOT_VERSION_ROOT/main"
touch "$BOOT_VERSION_ROOT/components/a/CMakeLists.txt" "$BOOT_VERSION_ROOT/components/ui_kit/CMakeLists.txt"
touch "$BOOT_VERSION_ROOT/components/a/src/one.cpp" "$BOOT_VERSION_ROOT/components/a/src/two.cpp" "$BOOT_VERSION_ROOT/main/app_main.cpp"

fail() { echo "FAIL: $1" >&2; exit 1; }
expect() {  # expect <version> <action>
  python3 "$tools_dir/boot_version.py" "$2" "$state" >/dev/null || fail "$2 failed"
  grep -q "\"$1\"" "$inc" || fail "after $2: wanted $1, header says $(cat "$inc")"
}
flash_and_commit() {
  expect "$1" flash
  python3 "$tools_dir/boot_version.py" commit "$state" || fail "commit failed"
}

expect 0.0.0 build
flash_and_commit 1.0.0
touch "$BOOT_VERSION_ROOT/components/a/src/three.cpp"
flash_and_commit 1.1.0
flash_and_commit 1.1.1
mkdir "$BOOT_VERSION_ROOT/components/docs_only"; touch "$BOOT_VERSION_ROOT/components/docs_only/README.md"
flash_and_commit 1.1.2
mkdir "$BOOT_VERSION_ROOT/components/b"; touch "$BOOT_VERSION_ROOT/components/b/CMakeLists.txt"
flash_and_commit 2.0.0
expect 2.0.0 build  # a build shows the last flashed version, unchanged

echo "boot_version_test ok"
