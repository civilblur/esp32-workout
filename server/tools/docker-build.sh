#!/usr/bin/env bash
# Build the image sibyl-workoutd:local with the network off. Needs vendor/ (tools/vendor.sh) and local base images.
set -euo pipefail
server="$(cd "$(dirname "$0")/.." && pwd)"
root="$(cd "$server/.." && pwd)"

die() {
  echo "docker-build: $*" >&2
  exit 1
}

[ -d "$server/vendor" ] || die "server/vendor is missing: run server/tools/vendor.sh first"
for image in rust:1-alpine alpine:3; do
  docker image inspect "$image" >/dev/null 2>&1 || die "base image $image is not local (this build never pulls)"
done
docker image inspect --format '{{range .Config.Env}}{{println .}}{{end}}' rust:1-alpine |
  grep -x 'RUST_VERSION=1.100.1' >/dev/null || die "rust:1-alpine is not RUST_VERSION 1.100.1"

docker build --network=none -f "$server/Dockerfile" -t sibyl-workoutd:local "$root"

size=$(docker image inspect --format '{{.Size}}' sibyl-workoutd:local)
echo "image sibyl-workoutd:local: $size bytes"
docker image ls sibyl-workoutd:local
