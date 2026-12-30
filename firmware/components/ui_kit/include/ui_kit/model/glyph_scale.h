#pragma once
// How the CJK fallback (ui_kit/cjk_font.h) draws a 16 px Unifont glyph beside a Saira line: scaled to the size the
// line asks for, and placed on the line's baseline. Pure, so the host tests check the pixels and the placement.
#include <cstdint>
#include <span>

namespace ui_kit {

inline constexpr int32_t kGlyphScaledMaxPx = 48;  // the largest size drawn (LVGL's glyph buffer is sized for it)

// A glyph source_width_px (8 or 16) wide in a 16 px cell, drawn size_px tall: its width (rounded).
int32_t get_scaled_width_px(int32_t source_width_px, int32_t size_px);

// Writes rows (16 rows of source_width_px / 8 bytes, most significant bit left) scaled to size_px tall into out, A8
// (0 = empty, 255 = covered), get_scaled_width_px wide, stride bytes from one row to the next. size_px from 1 to
// kGlyphScaledMaxPx; out holds size_px rows.
// - A multiple of 8 (16, 24, 32, 40, 48): snapped. Each source pixel s becomes a block ceil(size_px / 16) px square at
//   floor(s × size_px / 16), so every stroke has one even weight and the gaps between strokes stay open (UX review
//   2026-12-29: a box filter at 1.5× drew each stroke as one full row here and two half-grey ones there). 16 copies
//   the pixels as they are, 32 doubles them, 24 draws each as 2 × 2 at 1.5 px steps.
// - Any other size: a box filter, each pixel the share of it the source's set pixels cover (anti-aliased, softer).
void scale_glyph(std::span<const uint8_t> rows, int32_t source_width_px, int32_t size_px, std::span<uint8_t> out,
                 uint32_t stride);

// A line font's metrics, in px, as LVGL gives them.
struct LineMetrics {
  int32_t line_height = 0;  // the line box
  int32_t base_line = 0;    // the baseline above the line box's bottom
  int32_t top_px = 0;       // the top of the tallest Latin letter (Ö) above the baseline
  int32_t bottom_px = 0;    // the bottom of the descenders (g) relative to the baseline (negative: below it)
};

// How far below the baseline a wide (CJK) glyph's bottom sits: centred between the line's top_px and bottom_px,
// moved only as far as it must to stay inside the line box (bottom first when it cannot fit).
int32_t get_wide_descent_px(const LineMetrics& line, int32_t size_px);

// The same for a narrow glyph (symbols, half-width forms): Unifont's own baseline, two source rows above the cell's
// bottom, on the line's.
int32_t get_narrow_descent_px(const LineMetrics& line, int32_t size_px);

}  // namespace ui_kit
