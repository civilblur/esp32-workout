#!/usr/bin/env bash
# Downloads the pinned archives in tools/deps.txt into build/deps/
# (skips ones already there with the right hash). Uses curl, not CMake's downloader.
# Usage: tools/fetch_deps.sh [name ...]     no names = all
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
deps_dir="$repo_root/build/deps"
mkdir -p "$deps_dir"

is_wanted() {
  [[ $# -eq 1 ]] && return 0
  local name="$1" wanted
  shift
  for wanted in "$@"; do [[ "$wanted" == "$name" ]] && return 0; done
  return 1
}

get_sha256() { shasum -a 256 "$1" | cut -d ' ' -f 1; }

while read -r name url sha256; do
  [[ -z "$name" || "$name" == \#* ]] && continue
  is_wanted "$name" "$@" || continue
  archive="$deps_dir/$name.tar.gz"
  if [[ -f "$archive" && "$(get_sha256 "$archive")" == "$sha256" ]]; then
    continue
  fi
  echo "fetch_deps: $name"
  curl --fail --silent --show-error --location --retry 3 --output "$archive.part" "$url"
  actual="$(get_sha256 "$archive.part")"
  if [[ "$actual" != "$sha256" ]]; then
    echo "fetch_deps: $name hash mismatch: got $actual, want $sha256" >&2
    rm -f "$archive.part"
    exit 1
  fi
  mv "$archive.part" "$archive"
done < "$repo_root/tools/deps.txt"
