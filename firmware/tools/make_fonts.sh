#!/usr/bin/env bash
# Generates the LVGL fonts in components/ui_kit/src/ui/fonts/ (4 bpp, uncompressed) and checks their glyphs.
#   The type tokens' fonts (ui_kit/type_tokens.h): Saira (the SIBYL display font, a variable font) instanced at wdth 100
#   and wght 300/400/500 with fontTools, its digits frozen to the tabular `tnum` figures (tools/freeze_tnum.py), then
#   lv_font_conv with kerning kept. Latin only (the screen shows English; a character outside it draws as LVGL's
#   placeholder). Each font gets its role's line box (tools/fix_font_metrics.py):
#     font_label    12 px 500  box 16      font_button  15 px 500  box 20      font_body     16 px 400  box 22
#     font_item     20 px 400  box 26      font_title   28 px 300  box 32      font_readout  44 px 300  box 44
#     font_numeral  96 px 300  box 96 (the boot screen's coefficient: 0-9 and "-" only)
#   font_tag (12 px, box 16): the Japanese tags beside a label (DESIGN-LANGUAGE "Bilingual labels"), Noto Sans JP 400,
#   only the CJK characters of the copy table's en column (a small fixed set).
#   font_icon_ring 38: play alone, for the large play ring.
#   font_cjk.bin: the CJK fallback's glyph table (GNU Unifont, tools/make_cjk_font.py), for the `fonts` partition.
#   Icon fonts (font_icon 22, font_icon_tab 20, font_icon_small 16): only the icons of ui_kit/icons.h
#   (tools/icon_chars.py), cut out of the Material Symbols Rounded variable font and fixed at FILL 0, wght 300,
#   GRAD 0, opsz 20 (outline) with fontTools (python3 -m pip install fonttools) before lv_font_conv.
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

# Every range must contain at least one glyph of the font: lv_font_conv rejects an empty range.
latin_ranges=(-r 0x20-0x7E -r 0xA0-0x17F)
# – — · • → ← − … ‹ › × ° ’ “ ” (as code points: an argument starting with a non-ASCII dash confuses npx)
latin_symbol_ranges=(-r 0x2013,0x2014,0xB7,0x2022,0x2192,0x2190,0x2212,0x2026,0x2039,0x203A,0xD7,0xB0,0x2019,0x201C,0x201D)
# The readout: digits and the characters of a time or a quantity, and the letters of its units.
readout_ranges=(-r 0x20,0x25,0x2B,0x2E,0x2F,0x30-0x3A,0x41-0x5A,0x2212)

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

python3 -c "import fontTools" 2>/dev/null || { echo "make_fonts: needs fontTools (python3 -m pip install fonttools)" >&2; exit 1; }

# make_text_font <name> <size> <weight> <line box> [lv_font_conv range args...]: a static, tabular Saira instance,
# one per weight a run (two sizes of a weight share it).
made_weights=" "
make_text_font() {
  local name="$1" size="$2" weight="$3" box="$4"
  shift 4
  local ranges=("$@")
  [[ ${#ranges[@]} -eq 0 ]] && ranges=("${latin_ranges[@]}" "${latin_symbol_ranges[@]}")
  local instance="$font_dir/Saira-$weight.ttf" tabular="$font_dir/Saira-$weight-tnum.ttf"
  if [[ "$made_weights" != *" $weight "* ]]; then
    python3 -m fontTools.varLib.instancer -q "$font_dir/Saira-VariableFont.ttf" wght="$weight" wdth=100 -o "$instance"
    python3 tools/freeze_tnum.py "$instance" "$tabular"
    made_weights+="$weight "
  fi
  make_font "$name" "$size" "Saira-$weight-tnum.ttf" "" "${ranges[@]}"
  python3 tools/fix_font_metrics.py "$out_dir/$name.c" "$box"
}

# The type scale (ui_kit/type_tokens.h): name, px, weight, line box.
make_text_font font_label 12 500 16
make_text_font font_button 15 500 20
make_text_font font_body 16 400 22
make_text_font font_item 20 400 26
make_text_font font_title 28 300 32
make_text_font font_readout 44 300 44 "${readout_ranges[@]}"
make_text_font font_numeral 96 300 96 -r 0x20,0x2D,0x30-0x39

# The Japanese tags: every character of the copy table's en column from U+3000 on (tools/copy_chars.py).
tag_codes="$(python3 -c 'import sys; sys.path.insert(0, "tools"); from copy_chars import read_tag_codes; print(read_tag_codes("components/copy/include/copy/copy_table.inc"))')"
make_font font_tag 12 NotoSansJP-Regular.otf "" -r "$tag_codes"
python3 tools/fix_font_metrics.py "$out_dir/font_tag.c" 16

# The icons (ui_kit/icons.h, type tokens kTypeIcon*): a static instance of the variable font with only those glyphs.
icon_codes="$(python3 tools/icon_chars.py "$font_dir/MaterialSymbolsRounded.codepoints")"
icon_unicodes="$(python3 tools/icon_chars.py --unicodes)"
python3 -m fontTools.subset "$font_dir/MaterialSymbolsRounded.ttf" --unicodes="$icon_unicodes" --no-hinting \
  --layout-features='' --output-file="$font_dir/icons-subset.ttf"
python3 -m fontTools.varLib.instancer -q "$font_dir/icons-subset.ttf" FILL=0 wght=300 GRAD=0 opsz=20 \
  -o "$font_dir/MaterialSymbolsRounded-icons.ttf"
# An icon's line box is its size (the glyphs are drawn on a square em; ui_kit/type_tokens.h kTypeIcon*).
for icon_font in "font_icon 22" "font_icon_tab 20" "font_icon_small 16"; do
  read -r name size <<<"$icon_font"
  make_font "$name" "$size" MaterialSymbolsRounded-icons.ttf "" -r "$icon_codes"
  python3 tools/fix_font_metrics.py "$out_dir/$name.c" "$size"
done
# The large play ring's triangle (font_icon_ring): Music.dc.html's is 14 x 16 px; Material's fills 0.34 x 0.42 of its
# em, so 38 px. The pause bars are font_icon's.
ring_code="$(awk '$1 == "play_arrow" { print "0x" $2 }' "$font_dir/MaterialSymbolsRounded.codepoints")"
make_font font_icon_ring 38 MaterialSymbolsRounded-icons.ttf "" -r "$ring_code"
python3 tools/fix_font_metrics.py "$out_dir/font_icon_ring.c" 38
rm -f "$out_dir"/font_zh_*.c "$out_dir"/font_art_fu_*.c "$out_dir"/font_countdown*.c "$out_dir/font_row_word.c" \
  "$out_dir"/font_ring_*.c

python3 tools/make_cjk_font.py
python3 tools/check_glyphs.py
ls -l "$out_dir"
