#!/usr/bin/env bash
# Desktop simulator (LVGL + SDL2).
#   firmware/tools/sim.sh run [scenario]   build, then open the window (default: the first scenario)
#   firmware/tools/sim.sh list             build, then print scenario names
#   firmware/tools/sim.sh shots            build, then write build/sim-shots/<scenario>.png for every scenario and
#                                 build/sim-shots/index.html; then the layout system's checks (tools/check_roles.py,
#                                 tools/check_layout.py on build/sim-shots/layout.json) and the contact sheets
#                                 (tools/contact_sheet.py: contact-art.png …); exit 1 if any of it fails
#   firmware/tools/sim.sh walk <name>      build, then run that walk headless: a finger taps, types and drags; fails at the first
#                                 text it can't find or log line that doesn't come (setup.typing.sv, setup.wheels.sv);
#                                 a walk's shots go to build/sim-walks/<name>/ (app.first_run.sv)
#   firmware/tools/sim.sh web              build the browser version (Emscripten) to build/sim-web/index.html + sibyl_sim.js;
#                                 open index.html straight from disk, no server needed
#   firmware/tools/sim.sh shot <scenario>...   build, then write only these (a * matches any text, e.g. 'departures.*')
# Environment:
#   SIM_BILINGUAL=1   also the two-language variants (<state>.sv+zh_hk, .zh_hk+sv); by default only sv, zh_hk and en
#                     (owner decision 2026-12-03: one language at a time first)
#   SIM_LIGHT=1       the light appearance, written to build/sim-shots-light/ (its own index)
#   SIM_INDEX_UI_KIT=1  list the UI kit's gallery (ui_kit.*, developer screens) in index.html too; its PNGs are
#                     always written
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
build_dir="$repo_root/build/sim"
shots_dir="$repo_root/build/sim-shots"
[[ "${SIM_LIGHT:-}" == "1" ]] && shots_dir="$repo_root/build/sim-shots-light"
sim_binary="$build_dir/sibyl_sim"
job_count="$(sysctl -n hw.ncpu 2>/dev/null || nproc)"

show_usage() {
  echo "usage: firmware/tools/sim.sh run [scenario] | list | shots | shot <scenario>... | walk <name> | web" >&2
}

make_sim() {
  "$repo_root/tools/fetch_deps.sh" lvgl stb cjson
  cmake -S "$repo_root/sim" -B "$build_dir" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DFETCHCONTENT_BASE_DIR="$repo_root/build/fetchcontent" -DPINNED_DEPS_DIR="$repo_root/build/deps" >/dev/null
  cmake --build "$build_dir" --parallel "$job_count"
}

make_web() {
  local web_dir="$repo_root/build/sim-web"
  command -v emcc >/dev/null && command -v emcmake >/dev/null || { echo "sim.sh: emcc not found (brew install emscripten)" >&2; return 1; }
  local want_emcc have_emcc
  want_emcc="$(sed -n 's/^# toolchain-emcc \([^ ]*\) .*/\1/p' "$repo_root/tools/deps.txt")"
  have_emcc="$(emcc --version | head -1 | sed -n 's/.* \([0-9][^ ]*\)$/\1/p')"
  if [[ -z "$want_emcc" || "$have_emcc" != "$want_emcc" ]]; then
    echo "sim.sh: emcc is '$have_emcc', tools/deps.txt pins '$want_emcc'; install that version or update the pin" >&2
    return 1
  fi
  "$repo_root/tools/fetch_deps.sh" lvgl stb cjson
  emcmake cmake -S "$repo_root/sim" -B "$web_dir" -DCMAKE_BUILD_TYPE=Release \
    -DFETCHCONTENT_BASE_DIR="$repo_root/build/fetchcontent-web" -DPINNED_DEPS_DIR="$repo_root/build/deps" >/dev/null
  cmake --build "$web_dir" --parallel "$job_count"
  echo "sim.sh: $web_dir/index.html"
  ls -l "$web_dir/index.html" "$web_dir/sibyl_sim.js"
}

# build/sim-shots/index.html: a section per area (text before the first dot), a row per state, the language
# variants side by side captioned with the language, a filter per language. sim.* (the smoke test, the app's checks) is left out, and so is the UI
# kit's gallery (ui_kit.*) unless SIM_INDEX_UI_KIT=1: it is for developers, not for the owner. The layout proofs
# (states named width_*, e.g. home.width_120) are hidden until the "width proofs" filter is ticked.
write_shot_index() {
  local index_path="$shots_dir/index.html" built_at name
  built_at="$(date '+%Y-%m-%d %H:%M:%S')"
  {
    cat <<HTML
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>SIBYL SYSTEM OS screens</title>
<style>
  body { margin: 0; padding: 16px; background: #141414; color: #ddd; font: 14px/1.4 -apple-system, sans-serif; }
  h1 { margin: 0 0 8px; font-size: 18px; font-weight: 600; }
  h2 { margin: 32px 0 8px; font-size: 16px; border-bottom: 1px solid #333; padding-bottom: 4px; }
  h3 { margin: 16px 0 8px; font-size: 14px; font-family: ui-monospace, monospace; font-weight: 500; }
  .filters { display: flex; gap: 16px; flex-wrap: wrap; margin-bottom: 8px; }
  .filters label { cursor: pointer; }
  .row { display: flex; gap: 16px; flex-wrap: wrap; }
  figure { margin: 0; }
  img { display: block; width: 240px; height: 240px; border: 1px solid #444; }
  figcaption { margin-top: 4px; font-family: ui-monospace, monospace; font-size: 12px; }
  .failed-box { width: 240px; height: 240px; border: 1px solid #c33; display: flex; align-items: center; justify-content: center; color: #c33; box-sizing: border-box; }
  figcaption.failed { color: #f55; font-weight: 700; }
  .hidden { display: none; }
</style>
</head>
<body>
<h1>SIBYL SYSTEM OS screens &middot; built $built_at</h1>
<p>Contact sheets:
<a href="contact-art.png">artwork (every picture, both sizes)</a></p>
<div class="filters">
  <label><input type="checkbox" data-lang="sv" checked> sv</label>
  <label><input type="checkbox" data-lang="zh_hk" checked> zh_hk</label>
  <label><input type="checkbox" data-lang="en" checked> en</label>
HTML
    if [[ "${SIM_BILINGUAL:-}" == "1" ]]; then
      cat <<'HTML'
  <label><input type="checkbox" data-lang="sv+zh_hk" checked> sv+zh_hk</label>
  <label><input type="checkbox" data-lang="zh_hk+sv" checked> zh_hk+sv</label>
HTML
    fi
    cat <<'HTML'
  <label><input type="checkbox" data-proofs> width proofs (width_*)</label>
</div>
HTML
    for name in $("$sim_binary" --list); do
      [[ "$name" == sim.* ]] && continue  # sim.smoke and the app's checks (sim.app_*): no screens to look at
      [[ "$name" == ui_kit.* && "${SIM_INDEX_UI_KIT:-}" != "1" ]] && continue
      if [[ -e "$shots_dir/$name.png" ]]; then echo "$name"; else echo "FAILED $name"; fi
    done | awk '
      function close_row() { if (in_row) { print "</div></section>"; in_row = 0 } }
      function close_area() { close_row(); if (in_area) { print "</div>"; in_area = 0 } }
      {
        name = $0
        failed = 0
        if (sub(/^FAILED /, "", name)) failed = 1
        area = name; sub(/\..*/, "", area)
        rest = name; sub(/^[^.]*\./, "", rest)
        lang = ""; state = rest
        if (match(rest, /\.(sv|zh_hk|en|sv\+zh_hk|zh_hk\+sv)$/)) {
          lang = substr(rest, RSTART + 1); state = substr(rest, 1, RSTART - 1)
        }
        if (area != cur_area) { close_area(); print "<div class=\"area\"><h2>" area "</h2>"; in_area = 1; cur_area = area; cur_state = "" }
        if (state != cur_state) {
          close_row(); print "<section data-proof=\"" (state ~ /^width_/ ? 1 : 0) "\"><h3>" state "</h3><div class=\"row\">"; in_row = 1; cur_state = state
        }
        if (failed) {
          printf "<figure data-lang=\"%s\"><div class=\"failed-box\">no picture</div><figcaption class=\"failed\">%s FAILED</figcaption></figure>\n", lang, (lang == "" ? state : lang)
          next
        }
        printf "<figure data-lang=\"%s\"><a href=\"%s.png\"><img src=\"%s.png\" alt=\"%s\"></a><figcaption>%s</figcaption></figure>\n", lang, name, name, name, (lang == "" ? state : lang)
      }
      END { close_area() }'
    cat <<'HTML'
<script>
  const boxes = document.querySelectorAll('.filters input');
  function applyFilter() {
    const shown = new Set([...boxes].filter(b => b.checked && b.dataset.lang).map(b => b.dataset.lang));
    const showsProofs = document.querySelector('.filters input[data-proofs]').checked;
    document.querySelectorAll('figure[data-lang]').forEach(f => {
      const isProof = f.closest('section').dataset.proof === '1';
      f.classList.toggle('hidden', (f.dataset.lang !== '' && !shown.has(f.dataset.lang)) || (isProof && !showsProofs));
    });
    document.querySelectorAll('section').forEach(s => {
      s.classList.toggle('hidden', !s.querySelector('figure:not(.hidden)'));
    });
    document.querySelectorAll('.area').forEach(a => {
      a.classList.toggle('hidden', !a.querySelector('figure:not(.hidden)'));
    });
  }
  boxes.forEach(b => b.addEventListener('change', applyFilter));
  applyFilter();
</script>
</body>
</html>
HTML
  } > "$index_path"
  echo "sim.sh: wrote $index_path"
}

shoot() {  # <scenario> <png>; a failed scenario leaves no PNG
  "$sim_binary" --headless --scenario "$1" --shot "$2" || { rm -f "$2"; return 1; }
}

# The layout system's checks over the whole run (docs/superpowers/specs/2026-12-03-layout-system.md, section 4).
check_layout_system() {
  local failed=0
  python3 "$repo_root/tools/check_roles.py" || failed=1
  python3 "$repo_root/tools/check_layout.py" "$shots_dir/layout.json" || failed=1
  python3 "$repo_root/tools/contact_sheet.py" "$shots_dir" || failed=1
  return $failed
}

write_shots() {
  mkdir -p "$shots_dir"
  rm -f "$shots_dir"/*.png "$shots_dir/layout.json"
  export SIM_LAYOUT_JSON="$shots_dir/layout.json"
  local failed_count=0 shot_count=0 scenario
  while read -r scenario; do
    [[ -n "$scenario" ]] || continue
    shot_count=$((shot_count + 1))
    if shoot "$scenario" "$shots_dir/$scenario.png"; then
      echo "sim.sh: $scenario"
    else
      echo "sim.sh: $scenario FAILED" >&2
      failed_count=$((failed_count + 1))
    fi
  done < <("$sim_binary" --list)
  write_shot_index
  if ! check_layout_system; then
    echo "sim.sh: the layout system's checks FAILED" >&2
    failed_count=$((failed_count + 1))
  fi
  echo "sim.sh: $shot_count scenarios, $failed_count failed"
  [[ $failed_count -eq 0 ]]
}

write_picked_shots() {
  local pattern scenario failed_count=0 match_count
  mkdir -p "$shots_dir"
  for pattern in "$@"; do
    match_count=0
    while read -r scenario; do
      # shellcheck disable=SC2053  # the pattern is meant to glob
      [[ -n "$scenario" && "$scenario" == $pattern ]] || continue
      match_count=$((match_count + 1))
      if shoot "$scenario" "$shots_dir/$scenario.png"; then
        echo "$shots_dir/$scenario.png"
      else
        echo "sim.sh: $scenario FAILED" >&2
        failed_count=$((failed_count + 1))
      fi
    done < <("$sim_binary" --list)
    if [[ $match_count -eq 0 ]]; then
      echo "sim.sh: no scenario matches $pattern" >&2
      failed_count=$((failed_count + 1))
    fi
  done
  [[ $failed_count -eq 0 ]]
}

command="${1:-}"
case "$command" in
  run)
    make_sim
    if [[ -n "${2:-}" ]]; then
      exec "$sim_binary" --scenario "$2"
    fi
    exec "$sim_binary"
    ;;
  list)
    make_sim
    exec "$sim_binary" --list
    ;;
  shots)
    make_sim
    write_shots
    ;;
  walk)
    [[ -n "${2:-}" ]] || { show_usage; exit 2; }
    make_sim
    # The walk's shots go to build/sim-walks/<name>/ (relative to the repo root).
    cd "$repo_root"
    rm -rf "build/sim-walks/$2"
    mkdir -p "build/sim-walks/$2"
    exec "$sim_binary" --headless --scenario "$2" --walk
    ;;
  web)
    make_web
    ;;
  shot)
    shift
    [[ $# -gt 0 ]] || { show_usage; exit 2; }
    make_sim
    write_picked_shots "$@"
    ;;
  *)
    show_usage
    exit 2
    ;;
esac
