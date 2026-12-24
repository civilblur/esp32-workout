#!/usr/bin/env bash
# Generates the LVGL fonts in components/ui_kit/src/ui/fonts/ (4 bpp, uncompressed) and checks their glyphs.
#   The type tokens' fonts (ui_kit/type_tokens.h): Inter Regular (footnote 16, body 20), SemiBold (headline 20,
#   title2 26), Latin only (the screen shows English; a character outside them draws as LVGL's placeholder).
#   Icon fonts (font_icon 24, font_icon_tab 26, font_icon_large 48): only the icons of ui_kit/icons.h
#   (tools/icon_chars.py), cut out of the Material Symbols Rounded variable font and fixed at FILL 1, wght 500,
#   GRAD 0, opsz 24 with fontTools (python3 -m pip install fonttools) before lv_font_conv.
# Sources are pinned in tools/font_deps.txt and downloaded into build/fonts/. Each generated font goes through
# tools/fix_font_cmaps.py (lv_font_conv's "format 0 full" cmaps make LVGL draw a missing character as another one).
# The generated .c files are committed; run this when a font, a size or ui_kit/icons.h changes.
#
# Usage: tools/make_fonts.sh
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$repo_root"

font_conv=(npx --yes lv_font_conv@1.5.3)
font_dir="build/fonts"
out_dir="components/ui_kit/src/ui/fonts"

get_sha256() { shasum -a 256 "$1" | cut -d ' ' -f 1; }

mkdir -p "$font_dir" "$out_dir"
while read -r name url sha256; do
  [[ -z "$name" || "$name" == \#* ]] && continue
  if [[ ! -f "$font_dir/$name" || "$(get_sha256 "$font_dir/$name")" != "$sha256" ]]; then
    echo "make_fonts: download $name"
    curl --fail --silent --show-error --location --retry 3 --output "$font_dir/$name.part" "$url"
    if [[ "$(get_sha256 "$font_dir/$name.part")" != "$sha256" ]]; then
      echo "make_fonts: $name has the wrong sha256" >&2
      rm -f "$font_dir/$name.part"
      exit 1
    fi
    mv "$font_dir/$name.part" "$font_dir/$name"
  fi
done < tools/font_deps.txt

inter_regular="$font_dir/Inter-Regular.ttf"
inter_semibold="$font_dir/Inter-SemiBold.ttf"
if [[ ! -f "$inter_regular" || ! -f "$inter_semibold" ]]; then
  unzip -o -j -q "$font_dir/inter-4.1.zip" extras/ttf/Inter-Regular.ttf extras/ttf/Inter-SemiBold.ttf -d "$font_dir"
fi

# Every range must contain at least one glyph of the font: lv_font_conv rejects an empty range.
latin_ranges=(-r 0x20-0x7E -r 0xA0-0x17F)
# – — · • ● → ← − … and the keyboard and tab bar symbols ⇧ ⌫ ✓ ★ ☆ (as code points: an argument starting with a
# non-ASCII dash confuses npx)
latin_symbol_ranges=(-r 0x2013,0x2014,0xB7,0x2022,0x25CF,0x2192,0x2190,0x2212,0x2026,0x21E7,0x232B,0x2713,0x2605,0x2606,0x201D)

# make_font <name> <size> <font file> <fallback or ""> <lv_font_conv range/symbol args...>
make_font() {
  local name="$1" size="$2" font_file="$3" fallback="$4"
  shift 4
  local fallback_args=()
  [[ -n "$fallback" ]] && fallback_args=(--lv-fallback "$fallback")
  echo "make_fonts: $name"
  "${font_conv[@]}" --bpp 4 --size "$size" --format lvgl --no-compress \
    --font "$font_dir/$font_file" "$@" \
    --lv-include lvgl.h --lv-font-name "$name" "${fallback_args[@]+"${fallback_args[@]}"}" \
    -o "$out_dir/$name.c"
  python3 tools/fix_font_cmaps.py "$out_dir/$name.c"
}

# make_text_font <name> <size> <inter file>
make_text_font() {
  make_font "$1" "$2" "$3" "" "${latin_ranges[@]}" "${latin_symbol_ranges[@]}"
}

# The text scale (ui_kit/type_tokens.h): iOS's text styles at Dynamic Type "Large" times 1.2.
make_text_font font_footnote 16 Inter-Regular.ttf
make_text_font font_body 20 Inter-Regular.ttf
make_text_font font_headline 20 Inter-SemiBold.ttf
make_text_font font_title2 26 Inter-SemiBold.ttf

# The icons (ui_kit/icons.h, type tokens kTypeIcon*): a static instance of the variable font with only those glyphs.
python3 -c "import fontTools" 2>/dev/null || { echo "make_fonts: needs fontTools (python3 -m pip install fonttools)" >&2; exit 1; }
icon_codes="$(python3 tools/icon_chars.py "$font_dir/MaterialSymbolsRounded.codepoints")"
icon_unicodes="$(python3 tools/icon_chars.py --unicodes)"
python3 -m fontTools.subset "$font_dir/MaterialSymbolsRounded.ttf" --unicodes="$icon_unicodes" --no-hinting \
  --layout-features='' --output-file="$font_dir/icons-subset.ttf"
python3 -m fontTools.varLib.instancer -q "$font_dir/icons-subset.ttf" FILL=1 wght=500 GRAD=0 opsz=24 \
  -o "$font_dir/MaterialSymbolsRounded-icons.ttf"
make_font font_icon 24 MaterialSymbolsRounded-icons.ttf "" -r "$icon_codes"
make_font font_icon_tab 26 MaterialSymbolsRounded-icons.ttf "" -r "$icon_codes"
make_font font_icon_large 48 MaterialSymbolsRounded-icons.ttf "" -r "$icon_codes"
rm -f "$out_dir"/font_zh_*.c "$out_dir"/font_art_fu_*.c "$out_dir"/font_countdown*.c "$out_dir/font_row_word.c" \
  "$out_dir"/font_ring_*.c

python3 tools/check_glyphs.py
ls -l "$out_dir"
