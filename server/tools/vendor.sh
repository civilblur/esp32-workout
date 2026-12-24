#!/usr/bin/env bash
# Vendor the crates into server/vendor/ (git-ignored) for the offline Docker build.
set -euo pipefail
cd "$(dirname "$0")/.."
[ -f Cargo.lock ] || cargo generate-lockfile
# cargo prints a source-replacement snippet; it is discarded (never written to .cargo/config.toml on the host).
if ! cargo vendor --locked vendor >/dev/null; then
  echo "cargo vendor failed; retrying offline" >&2
  cargo vendor --locked --offline vendor >/dev/null
fi
echo "vendored $(find vendor -mindepth 1 -maxdepth 1 -type d | wc -l | tr -d ' ') crates"
