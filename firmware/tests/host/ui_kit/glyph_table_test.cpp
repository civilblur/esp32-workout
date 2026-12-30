// The CJK fallback's glyph table (ui_kit/model/glyph_table.h): parsing, lookup, the replacement character, and the
// committed table (components/ui_kit/src/ui/fonts/font_cjk.bin) against real song titles.
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "doctest/doctest.h"
#include "ui_kit/cjk_table_id.h"
#include "ui_kit/model/glyph_scale.h"
#include "ui_kit/model/glyph_table.h"
#include "ui_kit/text_fit.h"

using ui_kit::GlyphIndex;
using ui_kit::GlyphRef;
using ui_kit::GlyphTableHeader;

namespace {

void put_u16(std::vector<uint8_t>& out, uint32_t value) {
  out.push_back(static_cast<uint8_t>(value));
  out.push_back(static_cast<uint8_t>(value >> 8));
}

void put_u32(std::vector<uint8_t>& out, uint32_t value) {
  put_u16(out, value & 0xFFFF);
  put_u16(out, value >> 16);
}

struct TestBlock {
  uint32_t first;
  uint16_t span;
  uint8_t width_px;
  uint8_t flags;
  uint32_t bitmap_offset;
  uint32_t mask_offset;
};

// A table as tools/make_cjk_font.py writes it: header, blocks, masks, bitmap_bytes of bitmaps.
std::vector<uint8_t> make_table(const std::vector<TestBlock>& blocks, const std::vector<uint8_t>& masks,
                                uint32_t bitmap_bytes) {
  std::vector<uint8_t> table = {'C', 'J', 'K', 'T'};
  put_u32(table, 2);
  put_u32(table, static_cast<uint32_t>(blocks.size()));
  put_u32(table, static_cast<uint32_t>(masks.size()));
  put_u32(table, bitmap_bytes);
  put_u32(table, 0x12345678);  // the table id (not checked by the model)
  for (const TestBlock& block : blocks) {
    put_u32(table, block.first);
    put_u16(table, block.span);
    table.push_back(block.width_px);
    table.push_back(block.flags);
    put_u32(table, block.bitmap_offset);
    put_u32(table, block.mask_offset);
  }
  table.insert(table.end(), masks.begin(), masks.end());
  table.resize(table.size() + bitmap_bytes, 0);
  return table;
}

// A mask over 40 code points (two words) with bits 0, 3 and 33 set, then its counts (0 before word 0, 2 before word 1).
std::vector<uint8_t> make_mask() {
  std::vector<uint8_t> mask;
  put_u32(mask, 0b1001);
  put_u32(mask, 0b10);
  put_u16(mask, 0);
  put_u16(mask, 2);
  mask.resize(16, 0);  // aligned to 4
  return mask;
}

// U+0020 zero-width; U+3099 combining (16 px); U+4E00…U+4E27 masked (3 glyphs); U+FF61…U+FF62 narrow; U+FFFD.
std::vector<uint8_t> make_sample_table() {
  return make_table({{0x0020, 1, 0, 0, 0, 0},
                     {0x3099, 1, 16, 1, 0, 0},
                     {0x4E00, 40, 16, 2, 32, 0},
                     {0xFF61, 2, 8, 0, 32 + 3 * 32, 0},
                     {0xFFFD, 1, 16, 0, 32 + 3 * 32 + 2 * 16, 0}},
                    make_mask(), 32 + 3 * 32 + 2 * 16 + 32);
}

struct Loaded {
  std::vector<uint8_t> table;
  GlyphTableHeader header;
  std::optional<GlyphIndex> index;
};

Loaded load(std::vector<uint8_t> table) {
  Loaded loaded{.table = std::move(table), .header = {}, .index = std::nullopt};
  const auto header = ui_kit::parse_glyph_table_header(loaded.table);
  if (!header) return loaded;
  loaded.header = *header;
  const std::span<const uint8_t> index_bytes(loaded.table.data() + ui_kit::kGlyphTableHeaderBytes,
                                             loaded.table.size() - ui_kit::kGlyphTableHeaderBytes);
  loaded.index = GlyphIndex::make(*header, index_bytes.first(std::min(index_bytes.size(),
                                                                      ui_kit::get_glyph_index_bytes(*header))));
  return loaded;
}

std::vector<uint32_t> to_codepoints(std::string_view utf8) {
  std::vector<uint32_t> codes;
  for (size_t at = 0; at < utf8.size();) {
    const auto byte = static_cast<unsigned char>(utf8[at]);
    const size_t length = byte < 0x80 ? 1 : byte < 0xE0 ? 2 : byte < 0xF0 ? 3 : 4;
    uint32_t code = length == 1 ? byte : byte & (0xFF >> (length + 1));
    for (size_t next = 1; next < length; ++next) code = code << 6 | (static_cast<unsigned char>(utf8[at + next]) & 0x3F);
    codes.push_back(code);
    at += length;
  }
  return codes;
}

const Loaded& get_committed_table() {
  static const Loaded loaded = [] {
    std::ifstream file(CJK_TABLE_PATH, std::ios::binary);
    return load(std::vector<uint8_t>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()));
  }();
  return loaded;
}

}  // namespace

TEST_CASE("a sound table: plain, masked, narrow, combining and zero-width glyphs are found where they are") {
  const Loaded loaded = load(make_sample_table());
  REQUIRE(loaded.index);
  CHECK(loaded.index->get_glyph_count() == 1 + 1 + 3 + 2 + 1);
  const uint32_t bitmaps = static_cast<uint32_t>(ui_kit::kGlyphTableHeaderBytes + 5 * ui_kit::kGlyphBlockBytes + 16);

  const auto first = loaded.index->find(0x4E00);
  REQUIRE(first);
  CHECK(first->offset == bitmaps + 32);
  CHECK(first->width_px == 16);
  CHECK(loaded.index->find(0x4E03)->offset == bitmaps + 32 + 32);       // the block's second glyph
  CHECK(loaded.index->find(0x4E21)->offset == bitmaps + 32 + 2 * 32);   // bit 33: the third, in the second word
  CHECK_FALSE(loaded.index->find(0x4E01));                              // in the block's span, not in its mask
  CHECK_FALSE(loaded.index->find(0x4E28));                              // past the span

  const auto narrow = loaded.index->find(0xFF62);
  REQUIRE(narrow);
  CHECK(narrow->width_px == 8);
  CHECK(narrow->offset == bitmaps + 32 + 3 * 32 + 16);
  CHECK(loaded.index->find(0x3099)->is_combining);
  CHECK(loaded.index->find(0x0020)->width_px == 0);
}

TEST_CASE("a character in no font shows the replacement character; a control character shows nothing") {
  const Loaded loaded = load(make_sample_table());
  REQUIRE(loaded.index);
  const auto missing = loaded.index->find_shown(0x4E01);
  REQUIRE(missing);
  CHECK(missing->codepoint == ui_kit::kReplacementCodepoint);
  CHECK(loaded.index->find_shown(0x20BB7)->codepoint == ui_kit::kReplacementCodepoint);  // 𠮷, beyond the first plane
  const auto emoji = loaded.index->find_shown(0x1F3B5);  // 🎵: draws nothing
  REQUIRE(emoji);
  CHECK(emoji->codepoint == 0x1F3B5);
  CHECK(emoji->width_px == 0);
  CHECK(loaded.index->find_shown(0xE0067)->width_px == 0);  // a flag's tag character
  CHECK(loaded.index->find_shown(0x4E00)->codepoint == 0x4E00);
  CHECK_FALSE(loaded.index->find_shown('\t'));
  CHECK_FALSE(loaded.index->find_shown(0x85));
}

TEST_CASE("without U+FFFD a missing character finds nothing (LVGL then draws its box)") {
  const Loaded loaded = load(make_table({{0x4E00, 40, 16, 2, 0, 0}}, make_mask(), 3 * 32));
  REQUIRE(loaded.index);
  CHECK_FALSE(loaded.index->find_shown(0x4E01));
}

TEST_CASE("an unsound table is refused, not read past its end") {
  std::vector<uint8_t> wrong_magic = make_sample_table();
  wrong_magic[0] = 'U';
  CHECK_FALSE(ui_kit::parse_glyph_table_header(wrong_magic));
  CHECK_FALSE(ui_kit::parse_glyph_table_header(std::vector<uint8_t>(8, 0)));
  // Blocks out of order.
  CHECK_FALSE(load(make_table({{0x4E00, 1, 16, 0, 0, 0}, {0x3000, 1, 16, 0, 32, 0}}, {}, 64)).index);
  // Overlapping blocks.
  CHECK_FALSE(load(make_table({{0x3000, 4, 16, 0, 0, 0}, {0x3002, 1, 16, 0, 128, 0}}, {}, 160)).index);
  // A glyph past the bitmaps.
  CHECK_FALSE(load(make_table({{0x3000, 4, 16, 0, 0, 0}}, {}, 3 * 32)).index);
  // A mask past the masks.
  CHECK_FALSE(load(make_table({{0x4E00, 40, 16, 2, 0, 8}}, make_mask(), 3 * 32)).index);
  // A width LVGL cannot draw.
  CHECK_FALSE(load(make_table({{0x3000, 1, 12, 0, 0, 0}}, {}, 32)).index);
  // A first word's count that is not 0, a later one that is not the glyphs before it (would point past the block).
  std::vector<uint8_t> high_first = make_mask();
  high_first[8] = 1;
  CHECK_FALSE(load(make_table({{0x4E00, 40, 16, 2, 0, 0}}, high_first, 4 * 32)).index);
  std::vector<uint8_t> high_second = make_mask();
  high_second[10] = 9;
  CHECK_FALSE(load(make_table({{0x4E00, 40, 16, 2, 0, 0}}, high_second, 12 * 32)).index);
  // A version 1 table (before the table id).
  std::vector<uint8_t> old_version = make_sample_table();
  old_version[4] = 1;
  CHECK_FALSE(ui_kit::parse_glyph_table_header(old_version));
}

TEST_CASE("the header gives the table's id and its whole size") {
  const Loaded loaded = load(make_sample_table());
  REQUIRE(loaded.index);
  CHECK(loaded.header.table_id == 0x12345678);
  CHECK(ui_kit::get_glyph_table_bytes(loaded.header) == loaded.table.size());
}

TEST_CASE("the committed table draws Chinese, Japanese and Korean song titles") {
  const Loaded& loaded = get_committed_table();
  REQUIRE(loaded.index);
  CHECK(loaded.table.size() <= 768 * 1024);  // the fonts partition (partitions.csv)
  CHECK(ui_kit::get_glyph_table_bytes(loaded.header) == loaded.table.size());
  // The firmware's id is this table's: regenerate both with tools/make_cjk_font.py.
  CHECK(loaded.header.table_id == ui_kit::kCjkTableId);
  for (const std::string_view title :
       {"晴天", "孤勇者", "後來", "夜に駆ける", "紅蓮華", "ハルジオン", "残酷な天使のテーゼ", "봄날", "사랑해요",
        "다이너마이트", "똠양꿍", "뷁", "ＹＯＡＳＯＢＩ", "「アイドル」", "☆♪✨❤⭐", "가", "ｶﾀｶﾅ", "山﨑", "陶喆"}) {
    for (const uint32_t code : to_codepoints(title)) {
      INFO(title, " U+", std::hex, code);
      CHECK(loaded.index->find(code));
    }
  }
  CHECK(loaded.index->find(0x3099)->is_combining);  // a decomposed ガ's voicing mark draws over カ
  CHECK(loaded.index->find(0x200B)->width_px == 0);  // a zero-width space draws nothing
  CHECK(loaded.index->find(0xFE0F)->width_px == 0);  // nor the emoji variation selector
  // Left out to fit the partition: Han in none of GB 2312, JIS X 0208, Big5 level 1; they show U+FFFD.
  CHECK(loaded.index->find_shown(0x4E06)->codepoint == ui_kit::kReplacementCodepoint);  // 丆
  CHECK(loaded.index->find_shown(0x5803)->codepoint == ui_kit::kReplacementCodepoint);  // 堃 (Big5 level 2)
}

TEST_CASE("a mixed Latin and CJK title is cut on whole characters with the table's widths") {
  const Loaded& loaded = get_committed_table();
  REQUIRE(loaded.index);
  // As LVGL measures a body line: Saira for ASCII and "…" (here 9 px each), else the table's glyph at 16 px.
  const auto measure = [&loaded](std::string_view text) {
    int32_t width = 0;
    for (const uint32_t code : to_codepoints(text)) {
      if (code < 0x80 || code == 0x2026) {
        width += 9;
      } else if (const auto glyph = loaded.index->find_shown(code)) {
        width += glyph->is_combining ? 0 : ui_kit::get_scaled_width_px(glyph->width_px, 16);
      }
    }
    return width;
  };
  CHECK(measure("夜に駆ける") == 5 * 16);
  CHECK(measure("ｶﾀ") == 2 * 8);  // halfwidth katakana: narrow cells
  CHECK(ui_kit::fit_one_line("夜に駆ける (Racing Into The Night)", 100, measure) == "夜に駆ける…");
  CHECK(ui_kit::fit_one_line("Lemon 레몬 米津玄師", 95, measure) == "Lemon 레몬…");
  CHECK(ui_kit::fit_one_line("봄날", 100, measure) == "봄날");
}
