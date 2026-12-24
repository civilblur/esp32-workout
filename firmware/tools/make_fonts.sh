#!/usr/bin/env bash
# Generates the LVGL fonts in components/ui_kit/src/ui/fonts/ (4 bpp, uncompressed) and checks their glyphs.
#   The type tokens' fonts (ui_kit/type_tokens.h): Inter Regular (footnote 16, body 20), SemiBold (headline 20,
#   title2 26), Bold (countdown 64, countdown_large 140, countdown_row 60), Latin only.
#   Noto Sans HK (Regular for footnote/body, Medium for headline/title2): only the Chinese characters of the copy table
#   (tools/copy_chars.py), as font_zh_<name>; each Inter text font names it as its fallback (--lv-fallback), so
#   fonts.h needs no init code.
#   Countdown fonts: digits, U+2212 and ':' only (font_countdown_row also a long countdown's "h" and "d"), no kerning,
#   tabular digits (tools/tabular_digits.py).
#   Icon fonts (font_icon 24, font_icon_tab 26, font_icon_large 48): only the icons of ui_kit/icons.h
#   (tools/icon_chars.py), cut out of the Material Symbols Rounded variable font and fixed at FILL 1, wght 500,
#   GRAD 0, opsz 24 with fontTools (python3 -m pip install fonttools) before lv_font_conv.
# Sources are pinned in tools/font_deps.txt and downloaded into build/fonts/. Each generated font goes through
# tools/fix_font_cmaps.py (lv_font_conv's "format 0 full" cmaps make LVGL draw a missing character as another one).
# The generated .c files are committed; run this when a font, size or the copy table's Chinese changes.
#
# Usage: tools/make_fonts.sh
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$repo_root"

font_conv=(npx --yes lv_font_conv@1.5.3)
font_dir="build/fonts"
out_dir="components/ui_kit/src/ui/fonts"
copy_table="components/copy/include/copy/copy_table.inc"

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
inter_bold="$font_dir/Inter-Bold.ttf"
if [[ ! -f "$inter_regular" || ! -f "$inter_semibold" || ! -f "$inter_bold" ]]; then
  unzip -o -j -q "$font_dir/inter-4.1.zip" extras/ttf/Inter-Regular.ttf extras/ttf/Inter-SemiBold.ttf \
    extras/ttf/Inter-Bold.ttf -d "$font_dir"
fi

chinese_chars="$(python3 tools/copy_chars.py "$copy_table")"
# Every range must contain at least one glyph of the font: lv_font_conv rejects an empty range.
latin_ranges=(-r 0x20-0x7E -r 0xA0-0x17F)
# – — · • ● → ← − … and the keyboard and tab bar symbols ⇧ ⌫ ✓ ★ ☆ (as code points: an argument starting with a
# non-ASCII dash confuses npx)
latin_symbol_ranges=(-r 0x2013,0x2014,0xB7,0x2022,0x25CF,0x2192,0x2190,0x2212,0x2026,0x21E7,0x232B,0x2713,0x2605,0x2606,0x201D)
countdown_ranges=(-r 0x30-0x39 -r 0x3A -r 0x2212)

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

# make_text_font <name> <size> <inter file> <noto file>: the Chinese font first, as the Inter font's fallback.
make_text_font() {
  local name="$1" size="$2" inter_file="$3" noto_file="$4"
  make_font "font_zh_${name#font_}" "$size" "$noto_file" "" --symbols "$chinese_chars"
  make_font "$name" "$size" "$inter_file" "font_zh_${name#font_}" "${latin_ranges[@]}" "${latin_symbol_ranges[@]}"
}

# The text scale (ui_kit/type_tokens.h): iOS's text styles at Dynamic Type "Large" times 1.2.
make_text_font font_footnote 16 Inter-Regular.ttf NotoSansHK-Regular.otf
make_text_font font_body 20 Inter-Regular.ttf NotoSansHK-Regular.otf
make_text_font font_headline 20 Inter-SemiBold.ttf NotoSansHK-Medium.otf
make_text_font font_title2 26 Inter-SemiBold.ttf NotoSansHK-Medium.otf
# The countdown, Inter Bold with tabular digits (tools/tabular_digits.py), no kerning:
#   font_countdown        64 px  the commute card's number: digits, U+2212 and ':' only ("Gå nu" is in the word type)
#   font_countdown_large 140 px  the big countdown's number: the same
#   font_countdown_row    60 px  a Tidtabell row's number ("4" in "4 min", owner 2026-12-10): the same; the largest
#                                size whose line (45) fits the row's value line box (46: two heading lines, 68, less
#                                the caption word above, 22); with the Latin letters of a long countdown's larger part
#                                ("4h", "1d", A12, owner 2026-12-14: "stay within the same font"), so a card's and a
#                                row's "4h" match their "13" (Chinese "2 小時" stays in the heading role: too wide)
make_font font_countdown 64 Inter-Bold.ttf "" --no-kerning "${countdown_ranges[@]}"
make_font font_countdown_large 140 Inter-Bold.ttf "" --no-kerning "${countdown_ranges[@]}"
part_letters=""
for row in duration_days_part duration_hours_part; do
  part_letters+="$(python3 tools/copy_chars.py --row "$row" latin "$copy_table" | tr -cd 'a-zA-Z')"
done
make_font font_countdown_row 60 Inter-Bold.ttf "" --no-kerning "${countdown_ranges[@]}" --symbols "$part_letters"
python3 tools/tabular_digits.py "$out_dir/font_countdown.c" "$out_dir/font_countdown_large.c" \
  "$out_dir/font_countdown_row.c"
# Leave now's one word in a row value's place on a Resväg card and a Tidtabell row (owner 2026-12-13: "Gå" in the
# number's size, green, to read it from afar): the row value's face and size, only that copy row's characters, both
# languages in one font so its line holds the ring of "å" and the Chinese descent alike:
#   font_row_word      60 px  Inter Bold "Gå", Noto Sans HK Medium "出門"
go_latin="$(python3 tools/copy_chars.py --row leave_go latin "$copy_table")"
go_cjk="$(python3 tools/copy_chars.py --row leave_go cjk "$copy_table")"
make_font font_row_word 60 Inter-Bold.ttf "" --symbols "$go_latin" --font "$font_dir/NotoSansHK-Medium.otf" --symbols "$go_cjk"
# The same word in the big countdown's ring, at its number's size (owner 2026-12-13); a word wider than the ring leaves
# ("出門") takes ring_text there:
#   font_ring_word    140 px  Inter Bold "Gå", Noto Sans HK Medium "出門"
make_font font_ring_word 140 Inter-Bold.ttf "" --symbols "$go_latin" --font "$font_dir/NotoSansHK-Medium.otf" --symbols "$go_cjk"
# The ring's letter font (owner 2026-12-09): "Gå nu" and a long countdown's two lines ("21h" / "32min") in the big
# countdown's ring, about the digits' size. Only the characters of those copy rows (both languages) and the digits:
#   font_ring_text     64 px  Inter Bold, with font_zh_ring_text (Noto Sans HK Medium) as its fallback
ring_rows=(leave_now duration_days_part duration_hours_part duration_minutes_part)
ring_latin="0123456789"
ring_cjk=""
for row in "${ring_rows[@]}"; do
  ring_latin+="$(python3 tools/copy_chars.py --row "$row" latin "$copy_table" | tr -d '{}')"
  ring_cjk+="$(python3 tools/copy_chars.py --row "$row" cjk "$copy_table")"
done
make_font font_zh_ring_text 64 NotoSansHK-Medium.otf "" --symbols "$ring_cjk"
make_font font_ring_text 64 Inter-Bold.ttf font_zh_ring_text --symbols "$ring_latin"
# The ring's state word (owner 2026-12-13): "Inställd resa" in the number's place, on two lines, at the largest size
# whose ink clears the 254 ring (the smaller one) in both languages; only that copy row's characters:
#   font_ring_state    52 px  Inter Bold, with font_zh_ring_state (Noto Sans HK Medium) as its fallback
state_latin="$(python3 tools/copy_chars.py --row cancelled_trip latin "$copy_table")"
state_cjk="$(python3 tools/copy_chars.py --row cancelled_trip cjk "$copy_table")"
make_font font_zh_ring_state 52 NotoSansHK-Medium.otf "" --symbols "$state_cjk"
make_font font_ring_state 52 Inter-Bold.ttf font_zh_ring_state --symbols "$state_latin"

# The lunar birthday's picture (BD6, owner 2026-12-09): the character 福 alone, Noto Sans HK Medium, at the sizes the
# picture draws it (art_scene.cpp's em square, 330 of 1000, alone and at the combined picture's 60 %, in the 160 px
# event picture and the 202 px contact-sheet stage): 53 and 32 at 160, 67 and 40 at 202 (ui_kit/art.cpp picks the
# largest not over the em; a smaller picture needs its sizes added here).
for fu_size in 32 40 53 67; do
  make_font "font_art_fu_$fu_size" "$fu_size" NotoSansHK-Medium.otf "" --symbols "福"
done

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
rm -f "$out_dir/font_large.c" "$out_dir/font_zh_large.c" "$out_dir/font_countdown_small.c" \
  "$out_dir/font_caption.c" "$out_dir/font_zh_caption.c" "$out_dir/font_title.c" "$out_dir/font_zh_title.c" \
  "$out_dir/font_leave_now.c" "$out_dir/font_zh_leave_now.c" "$out_dir/font_zh_countdown.c" \
  "$out_dir/font_countdown_medium.c"

python3 tools/check_glyphs.py
ls -l "$out_dir"
