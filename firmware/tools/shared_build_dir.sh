# Sourced by tools/*.sh. Sets shared_build_dir: the main checkout's firmware/build/ folder (git-ignored), shared by
# every worktree of this repo so dependency downloads happen once. Falls back to this checkout's build/ outside git.
# GIT_DIR is cleared for the call: device.sh exports GIT_DIR=/nonexistent, which would send a re-executed run to the
# worktree's own build/.
# Expects repo_root (the firmware/ folder) to be set.
shared_build_dir="$repo_root/build"
if git_common_dir="$(env -u GIT_DIR git -C "$repo_root" rev-parse --path-format=absolute --git-common-dir 2>/dev/null)"; then
  shared_build_dir="$(cd "$git_common_dir/.." && pwd)/firmware/build"
fi
