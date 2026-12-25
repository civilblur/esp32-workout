#!/usr/bin/env bash
# Build the web app, then the image with the network off. Needs vendor/ (tools/vendor.sh), web/node_modules (npm ci
# in web/) and local base images.
# The image is tagged sibyl-workoutd:<short sha>. It also gets sibyl-workoutd:local, the tag compose.yaml runs, only
# when HEAD is main's commit and the tree is clean: a branch build must never reach the real server.
# --tags prints the tags and builds nothing.
set -euo pipefail
server="$(cd "$(dirname "$0")/.." && pwd)"
root="$(cd "$server/.." && pwd)"

die() {
  echo "docker-build: $*" >&2
  exit 1
}

image_tags() {
  local head main changes
  head=$(git -C "$root" rev-parse HEAD)
  echo "sibyl-workoutd:$(git -C "$root" rev-parse --short HEAD)"
  main=$(git -C "$root" rev-parse -q --verify refs/heads/main) || return 0
  # Assigned first and checked: `set -e` does not reach into `$(image_tags)`, and a failing git must not read as a clean
  # tree.
  changes=$(git -C "$root" status --porcelain --untracked-files=normal) || return 1
  if [ "$head" = "$main" ] && [ -z "$changes" ]; then
    echo sibyl-workoutd:local
  fi
}

if [ "${1:-}" = --tags ]; then
  # As the build reads them, so the test sees what the build would.
  tags=$(image_tags)
  echo "$tags"
  exit 0
fi

[ -d "$server/vendor" ] || die "server/vendor is missing: run server/tools/vendor.sh first"
[ -d "$server/web/node_modules" ] || die "run npm ci in server/web first"
for image in rust:1-alpine alpine:3; do
  docker image inspect "$image" >/dev/null 2>&1 || die "base image $image is not local (this build never pulls)"
done
docker image inspect --format '{{range .Config.Env}}{{println .}}{{end}}' rust:1-alpine |
  grep -x 'RUST_VERSION=1.100.1' >/dev/null || die "rust:1-alpine is not RUST_VERSION 1.100.1"

# The image never runs npm: the web app is built here and copied in with server/ (W16).
npm --prefix "$server/web" run build
[ -f "$server/web/dist/index.html" ] || die "server/web/dist/index.html is missing after the web build"

# After the web build: what it may have changed in the tree counts too.
tags=$(image_tags)
tag_args=()
for tag in $tags; do tag_args+=(-t "$tag"); done

docker build --network=none -f "$server/Dockerfile" "${tag_args[@]}" "$root"

for tag in $tags; do
  size=$(docker image inspect --format '{{.Size}}' "$tag")
  echo "image $tag: $size bytes"
  docker image ls "$tag"
done
