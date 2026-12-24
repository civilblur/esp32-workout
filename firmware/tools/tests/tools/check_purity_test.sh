#!/usr/bin/env bash
# Tests tools/check_purity.py against a temp tree: a bad include fails and names the file; comments and std includes pass.
set -euo pipefail
repo_root="$(cd "$(dirname "$0")/../../.." && pwd)"  # firmware/
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/components/x/src/model"
file="$tmp/components/x/src/model/a.cpp"

printf '#include "esp_log.h"\n' > "$file"
if out="$(PURITY_ROOT="$tmp" python3 "$repo_root/tools/check_purity.py" 2>&1)"; then echo "FAIL: esp_log.h passed" >&2; exit 1; fi
[[ "$out" == *"components/x/src/model/a.cpp"* ]] || { echo "FAIL: file not named: $out" >&2; exit 1; }

printf '#include <vector>\n// nvs canvas esp_\n' > "$file"
PURITY_ROOT="$tmp" python3 "$repo_root/tools/check_purity.py" >/dev/null || { echo "FAIL: clean file rejected" >&2; exit 1; }

mkdir -p "$tmp/components/routines/src/service"
printf '#include "demo/api.h"\n' > "$tmp/components/routines/src/service/b.cpp"
if PURITY_ROOT="$tmp" python3 "$repo_root/tools/check_purity.py" >/dev/null 2>&1; then echo "FAIL: demo/ include passed" >&2; exit 1; fi

for bad in 'esp_foo/bar.h' 'FreeRTOS.h' 'freertos/task.h' 'driver/gpio.h'; do
  printf '#include "%s"\n' "$bad" > "$file"
  if PURITY_ROOT="$tmp" python3 "$repo_root/tools/check_purity.py" >/dev/null 2>&1; then echo "FAIL: $bad passed" >&2; exit 1; fi
done
printf '#include <vector>\n' > "$file"
rm "$tmp/components/routines/src/service/b.cpp"
mkdir -p "$tmp/components/routines/src/ui" "$tmp/components/routines/src/adapter"
for dir in ui adapter; do
  printf '#include "demo/x.h"\n' > "$tmp/components/routines/src/$dir/c.cpp"
  if PURITY_ROOT="$tmp" python3 "$repo_root/tools/check_purity.py" >/dev/null 2>&1; then echo "FAIL: demo/ in $dir passed" >&2; exit 1; fi
  rm "$tmp/components/routines/src/$dir/c.cpp"
done
printf '#include "esp_log.h"\n' > "$tmp/components/routines/src/adapter/d.cpp"
PURITY_ROOT="$tmp" python3 "$repo_root/tools/check_purity.py" >/dev/null || { echo "FAIL: adapter may include esp" >&2; exit 1; }

python3 "$repo_root/tools/check_purity.py" >/dev/null || { echo "FAIL: repo not pure" >&2; exit 1; }
echo "check_purity ok"
