#include <array>
#include <optional>

#include "doctest/doctest.h"
#include "ui_kit/ink.h"

// What a line of glyphs draws (ui_kit/ink.h), on synthetic glyphs: the Resväg route line's gaps are measured between
// what is drawn (owner 2026-12-10), and the big countdown centres its block on its ink (owner 2026-12-11).

using ui_kit::get_centring_shift;
using ui_kit::get_icon_trim;
using ui_kit::get_line_ink;
using ui_kit::GlyphInk;
using ui_kit::IconTrim;
using ui_kit::InkBox;

namespace {

// A 26 px line whose baseline is 6 px above its bottom (base_line 6): a glyph standing on it (ofs_y 0) with box_h 18
// draws from y 2 to y 19.
constexpr int32_t kLineHeight = 26;
constexpr int32_t kBaseLine = 6;

// A "1": 14 px of advance, its 6 px stroke 5 px in.
constexpr GlyphInk kOne{.advance = 14, .ofs_x = 5, .box_w = 6, .ofs_y = 0, .box_h = 18};
// A "3": 14 px of advance, its 11 px of ink 1 px in.
constexpr GlyphInk kThree{.advance = 14, .ofs_x = 1, .box_w = 11, .ofs_y = 0, .box_h = 18};
// A space: an advance, nothing drawn.
constexpr GlyphInk kSpace{.advance = 6, .ofs_x = 0, .box_w = 0, .ofs_y = 0, .box_h = 0};

}  // namespace

TEST_CASE("line_ink_skips_side_bearings: a 1 narrower than its advance draws from its ofs_x") {
  const std::array glyphs{kOne};
  const std::optional<InkBox> ink = get_line_ink(glyphs, kLineHeight, kBaseLine, 0);
  REQUIRE(ink);
  CHECK(ink->x1 == 5);
  CHECK(ink->x2 == 10);
  CHECK(ink->y1 == 2);
  CHECK(ink->y2 == 19);
}

TEST_CASE("line_ink_unions_glyphs: 13 draws from the 1's ink to the 3's") {
  const std::array glyphs{kOne, kThree};
  const std::optional<InkBox> ink = get_line_ink(glyphs, kLineHeight, kBaseLine, 0);
  REQUIRE(ink);
  CHECK(ink->x1 == 5);
  CHECK(ink->x2 == 14 + 1 + 11 - 1);
  // A descender (ofs_y below the baseline) and a taller glyph widen the box down and up.
  const std::array tall{kOne, GlyphInk{.advance = 14, .ofs_x = 1, .box_w = 11, .ofs_y = -4, .box_h = 24}};
  const std::optional<InkBox> both = get_line_ink(tall, kLineHeight, kBaseLine, 0);
  REQUIRE(both);
  CHECK(both->y1 == 0);
  CHECK(both->y2 == 23);
}

TEST_CASE("line_ink_counts_letter_space: each glyph after the first moves by it") {
  const std::array glyphs{kOne, kThree};
  const std::optional<InkBox> ink = get_line_ink(glyphs, kLineHeight, kBaseLine, 2);
  REQUIRE(ink);
  CHECK(ink->x1 == 5);
  CHECK(ink->x2 == 14 + 2 + 1 + 11 - 1);
}

TEST_CASE("empty_line_has_no_ink: spaces only draw nothing") {
  const std::array glyphs{kSpace, kSpace};
  CHECK_FALSE(get_line_ink(glyphs, kLineHeight, kBaseLine, 0));
  CHECK_FALSE(get_line_ink({}, kLineHeight, kBaseLine, 0));
  // A space before a glyph still moves it.
  const std::array spaced{kSpace, kOne};
  const std::optional<InkBox> ink = get_line_ink(spaced, kLineHeight, kBaseLine, 0);
  REQUIRE(ink);
  CHECK(ink->x1 == 6 + 5);
}

// Owner 2026-12-13 ("Gå" sits low in the ring): a line is centred on its letters' body, not on a mark above it. With a
// capital or a digit in the line (is_on_cap_line), the top is the cap line: å's ring above it does not count.
TEST_CASE("line_ink_top_is_cap_line: a mark above the capitals' top is not counted") {
  // A "G" from y 2 (cap line) and an "å" whose ring reaches y -8: the line's top stays at the G's.
  const GlyphInk capital{.advance = 20, .ofs_x = 1, .box_w = 18, .ofs_y = 0, .box_h = 18, .is_on_cap_line = true};
  const GlyphInk ringed{.advance = 14, .ofs_x = 1, .box_w = 12, .ofs_y = 0, .box_h = 28};
  const std::array glyphs{capital, ringed};
  const std::optional<InkBox> ink = get_line_ink(glyphs, kLineHeight, kBaseLine, 0);
  REQUIRE(ink);
  CHECK(ink->y1 == 2);
  CHECK(ink->y2 == 19);
  CHECK(ink->x1 == 1);
  CHECK(ink->x2 == 20 + 1 + 12 - 1);  // across, the mark's glyph still counts whole
  // Without a capital or digit (Chinese, "min"), the whole ink counts.
  const std::array lower{ringed};
  const std::optional<InkBox> whole = get_line_ink(lower, kLineHeight, kBaseLine, 0);
  REQUIRE(whole);
  CHECK(whole->y1 == -8);
  // Two capitals: the cap line is the higher top (a round G overshoots a flat H).
  const GlyphInk overshoot{.advance = 20, .ofs_x = 1, .box_w = 18, .ofs_y = -1, .box_h = 20, .is_on_cap_line = true};
  const std::array both{capital, overshoot, ringed};
  const std::optional<InkBox> top = get_line_ink(both, kLineHeight, kBaseLine, 0);
  REQUIRE(top);
  CHECK(top->y1 == 1);
  CHECK(top->y2 == 20);
}

TEST_CASE("icon_trim_moves_glyph_to_left_edge: the label its box_w wide, its text moved left by ofs_x") {
  const IconTrim trim = get_icon_trim(GlyphInk{.advance = 24, .ofs_x = 3, .box_w = 14, .ofs_y = 2, .box_h = 20});
  CHECK(trim.width == 14);
  CHECK(trim.pad_left == -3);
  // Nothing drawn: the glyph's advance, unmoved.
  const IconTrim blank = get_icon_trim(GlyphInk{.advance = 24});
  CHECK(blank.width == 24);
  CHECK(blank.pad_left == 0);
}

TEST_CASE("centring_shift_rounds_half_away: the middle of [low, high] onto the middle of [from, to]") {
  // An even span (0..9, middle 4.5) and an even ink (2..5, middle 3.5): 1.
  CHECK(get_centring_shift(0, 9, 2, 5) == 1);
  // Odd spans: 0..10 (middle 5) and 0..3 (middle 1.5): 3.5 rounds away from 0 to 4.
  CHECK(get_centring_shift(0, 10, 0, 3) == 4);
  // The same the other way: -3.5 to -4.
  CHECK(get_centring_shift(0, 3, 0, 10) == -4);
  // Already centred: 0.
  CHECK(get_centring_shift(10, 20, 14, 16) == 0);
}

// Spec §8: "Gå om", the digits and "min" form one block, centred down the ring from the top of the first line's ink to
// the bottom of the last's, not on their label boxes.
TEST_CASE("block_centred_on_ink_not_boxes") {
  const InkBox ring{.x1 = 0, .y1 = 0, .x2 = 287, .y2 = 287};  // the 288 ring
  // "Gå om" drawn 80..100, the digits 110..200, "min" 210..225 (its box would reach further down): the ink's middle
  // (152.5) moves onto the ring's (143.5).
  const std::array<InkBox, 3> lines{InkBox{.x1 = 104, .y1 = 80, .x2 = 183, .y2 = 100},
                                    InkBox{.x1 = 84, .y1 = 110, .x2 = 203, .y2 = 200},
                                    InkBox{.x1 = 124, .y1 = 210, .x2 = 163, .y2 = 225}};
  CHECK(ui_kit::get_ring_block_shift(ring, lines, 116.0) == -9);
  // A value alone ("Gå nu") is centred on its own ink.
  const std::array<InkBox, 1> alone{InkBox{.x1 = 90, .y1 = 120, .x2 = 197, .y2 = 151}};
  CHECK(ui_kit::get_ring_block_shift(ring, alone, 116.0) == 8);
  CHECK(ui_kit::get_ring_block_shift(ring, std::span<const InkBox>{}, 116.0) == 0);
}

// Spec §8: "A word too wide at the top of the 254 ring moves the block down by just what the clearance rule needs."
TEST_CASE("wide_top_word_moves_block_down_in_small_ring") {
  const InkBox ring{.x1 = 0, .y1 = 0, .x2 = 253, .y2 = 253};  // the 254 ring, centre 127
  // The block 40..200 is centred by 7 (its top at 47, 80 above the centre); a top word 160 px wide (half 80) clears
  // a 99 px circle only 58.3 above the centre: 22 px further down.
  const std::array<InkBox, 3> wide{InkBox{.x1 = 47, .y1 = 40, .x2 = 206, .y2 = 60},
                                   InkBox{.x1 = 70, .y1 = 70, .x2 = 183, .y2 = 180},
                                   InkBox{.x1 = 107, .y1 = 190, .x2 = 146, .y2 = 200}};
  CHECK(ui_kit::get_ring_block_shift(ring, wide, 99.0) == 29);
  // A narrow top word (half 30) clears where it is: only the centring.
  std::array<InkBox, 3> narrow = wide;
  narrow[0].x1 = 97;
  narrow[0].x2 = 156;
  CHECK(ui_kit::get_ring_block_shift(ring, narrow, 99.0) == 7);
}
