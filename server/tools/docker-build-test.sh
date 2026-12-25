#!/usr/bin/env bash
# Test docker-build.sh's tagging rule in a throwaway repo, with its --tags dry run (no Docker, no npm).
set -euo pipefail
tools="$(cd "$(dirname "$0")" && pwd)"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Only the throwaway repo: no user config, hooks or signing.
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@invalid GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@invalid

repo="$tmp/repo"
mkdir -p "$repo/server/tools"
cp "$tools/docker-build.sh" "$repo/server/tools/"
g() { git -C "$repo" "$@"; }
g init -q -b main
g add .
g commit -qm one

failed=0
check() { # <case> <want local: yes|no>
  local sha got want
  sha=$(g rev-parse --short HEAD)
  want="sibyl-workoutd:$sha"
  [ "$2" = no ] || want="$want"$'\n'"sibyl-workoutd:local"
  got=$("$repo/server/tools/docker-build.sh" --tags 2>&1) || got="exit $?: $got"
  if [ "$got" = "$want" ]; then
    echo "ok: $1"
  else
    echo "FAILED: $1: got '${got//$'\n'/ }', want '${want//$'\n'/ }'"
    failed=1
  fi
}

check "clean main gets :local" yes
g checkout -q --detach
check "detached at main's commit (the test queue) gets :local" yes
g checkout -q -b feature
g commit -q --allow-empty -m two
check "a branch commit gets no :local" no
g checkout -q main
touch "$repo/untracked"
check "main with an untracked file gets no :local" no
rm "$repo/untracked"
echo '# change' >>"$repo/server/tools/docker-build.sh"
check "main with a changed file gets no :local" no
g checkout -q -- .
echo broken >"$repo/.git/index"
got=$("$repo/server/tools/docker-build.sh" --tags 2>/dev/null) && got="exit 0: $got"
case "$got" in
  *"exit 0"* | *:local*) echo "FAILED: a failing git status: got '${got//$'\n'/ }'" && failed=1 ;;
  *) echo "ok: a failing git status stops the script" ;;
esac
rm "$repo/.git/index"
g reset -q
g branch -q -m main other
check "no main branch gets no :local" no

[ "$failed" -eq 0 ] || exit 1
echo "DOCKER TAGS OK"
