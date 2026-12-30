#include "ui_kit/model/glyph_table.h"

#include <algorithm>
#include <array>
#include <bit>

namespace ui_kit {
namespace {

constexpr std::array<uint8_t, 4> kMagic = {'C', 'J', 'K', 'T'};
constexpr uint32_t kVersion = 2;
constexpr uint32_t kBlockMaxCount = 4096;              // far above the 97 of tools/make_cjk_font.py
constexpr uint32_t kIndexMaxBytes = 256 * 1024;        // the index is kept in memory: refuse a silly one
constexpr uint8_t kCombiningFlag = 1;
constexpr uint8_t kMaskedFlag = 2;

uint32_t get_u32(std::span<const uint8_t> bytes, size_t at) {
  return static_cast<uint32_t>(bytes[at]) | static_cast<uint32_t>(bytes[at + 1]) << 8 |
         static_cast<uint32_t>(bytes[at + 2]) << 16 | static_cast<uint32_t>(bytes[at + 3]) << 24;
}

uint16_t get_u16(std::span<const uint8_t> bytes, size_t at) {
  return static_cast<uint16_t>(bytes[at] | bytes[at + 1] << 8);
}

struct Block {
  uint32_t first_codepoint;
  uint32_t span;
  uint8_t width_px;
  uint8_t flags;
  uint32_t bitmap_offset;  // from the bitmaps' start
  uint32_t mask_offset;    // from the masks' start
};

Block get_block(std::span<const uint8_t> bytes, size_t index) {
  const size_t at = index * kGlyphBlockBytes;
  return {.first_codepoint = get_u32(bytes, at),
          .span = get_u16(bytes, at + 4),
          .width_px = bytes[at + 6],
          .flags = bytes[at + 7],
          .bitmap_offset = get_u32(bytes, at + 8),
          .mask_offset = get_u32(bytes, at + 12)};
}

uint32_t get_word_count(const Block& block) { return (block.span + 31) / 32; }

// A masked block's mask and counts: word_count u32 words, then word_count u16 counts.
size_t get_mask_bytes(const Block& block) { return size_t{get_word_count(block)} * 6; }

bool is_control(uint32_t codepoint) { return codepoint < 0x20 || (codepoint >= 0x7F && codepoint <= 0x9F); }

bool is_emoji(uint32_t codepoint) {
  return (codepoint >= 0x1F000 && codepoint <= 0x1FAFF) || (codepoint >= 0xE0000 && codepoint <= 0xE007F);
}

}  // namespace

std::optional<GlyphTableHeader> parse_glyph_table_header(std::span<const uint8_t> bytes) {
  if (bytes.size() < kGlyphTableHeaderBytes || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin()) ||
      get_u32(bytes, 4) != kVersion) {
    return std::nullopt;
  }
  const GlyphTableHeader header{.block_count = get_u32(bytes, 8),
                                .mask_bytes = get_u32(bytes, 12),
                                .bitmap_bytes = get_u32(bytes, 16),
                                .table_id = get_u32(bytes, 20)};
  if (header.block_count == 0 || header.block_count > kBlockMaxCount || header.mask_bytes > kIndexMaxBytes) {
    return std::nullopt;
  }
  return header;
}

size_t get_glyph_index_bytes(const GlyphTableHeader& header) {
  return size_t{header.block_count} * kGlyphBlockBytes + header.mask_bytes;
}

uint64_t get_glyph_table_bytes(const GlyphTableHeader& header) {
  return kGlyphTableHeaderBytes + uint64_t{get_glyph_index_bytes(header)} + header.bitmap_bytes;
}

size_t get_glyph_bytes(uint8_t width_px) { return size_t{width_px} / 8 * kGlyphCellPx; }

std::optional<GlyphIndex> GlyphIndex::make(const GlyphTableHeader& header, std::span<const uint8_t> index_bytes) {
  if (index_bytes.size() < get_glyph_index_bytes(header)) return std::nullopt;
  const std::span<const uint8_t> masks = index_bytes.subspan(size_t{header.block_count} * kGlyphBlockBytes);
  size_t glyph_count = 0;
  uint32_t next_codepoint = 0;  // the first code point after the block before
  for (size_t index = 0; index < header.block_count; ++index) {
    const Block block = get_block(index_bytes, index);
    const bool has_width = block.width_px == 0 || block.width_px == 8 || block.width_px == 16;
    if (!has_width || block.span == 0 || block.first_codepoint < next_codepoint || block.first_codepoint > 0xFFFF) {
      return std::nullopt;
    }
    next_codepoint = block.first_codepoint + block.span;
    uint64_t block_glyphs = block.span;
    if ((block.flags & kMaskedFlag) != 0) {
      if (block.mask_offset % 4 != 0 || block.mask_offset + uint64_t{get_mask_bytes(block)} > masks.size()) {
        return std::nullopt;
      }
      // Every word's count is the glyphs of the words before it: a lookup's glyph number then stays in its block.
      uint64_t before = 0;
      for (uint32_t word = 0; word < get_word_count(block); ++word) {
        const uint16_t count = get_u16(masks, block.mask_offset + size_t{get_word_count(block)} * 4 + size_t{word} * 2);
        if (count != before) return std::nullopt;
        before += static_cast<uint64_t>(std::popcount(get_u32(masks, block.mask_offset + size_t{word} * 4)));
      }
      block_glyphs = before;
    }
    if (block.bitmap_offset + block_glyphs * get_glyph_bytes(block.width_px) > header.bitmap_bytes) {
      return std::nullopt;
    }
    glyph_count += static_cast<size_t>(block_glyphs);
  }
  return GlyphIndex(header, index_bytes.first(get_glyph_index_bytes(header)), glyph_count);
}

std::optional<GlyphRef> GlyphIndex::find(uint32_t codepoint) const {
  // The last block starting at or before codepoint (binary search over the sorted blocks).
  size_t low = 0;
  size_t high = header_.block_count;
  while (low < high) {
    const size_t middle = (low + high) / 2;
    if (get_u32(bytes_, middle * kGlyphBlockBytes) <= codepoint) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  if (low == 0) return std::nullopt;
  const Block block = get_block(bytes_, low - 1);
  const uint32_t at = codepoint - block.first_codepoint;
  if (at >= block.span) return std::nullopt;
  uint32_t glyph = at;  // the glyph's number in its block
  if ((block.flags & kMaskedFlag) != 0) {
    const std::span<const uint8_t> masks = bytes_.subspan(size_t{header_.block_count} * kGlyphBlockBytes);
    const uint32_t word_index = at / 32;
    const uint32_t bit = at % 32;
    const uint32_t word = get_u32(masks, block.mask_offset + size_t{word_index} * 4);
    if ((word >> bit & 1u) == 0) return std::nullopt;
    const uint16_t before = get_u16(masks, block.mask_offset + size_t{get_word_count(block)} * 4 + size_t{word_index} * 2);
    glyph = before + static_cast<uint32_t>(std::popcount(bit == 0 ? 0u : word & ((1u << bit) - 1u)));
  }
  const auto bitmap_start = static_cast<uint32_t>(kGlyphTableHeaderBytes + bytes_.size());
  return GlyphRef{.codepoint = codepoint,
                  .offset = bitmap_start + block.bitmap_offset +
                            glyph * static_cast<uint32_t>(get_glyph_bytes(block.width_px)),
                  .width_px = block.width_px,
                  .is_combining = (block.flags & kCombiningFlag) != 0};
}

std::optional<GlyphRef> GlyphIndex::find_shown(uint32_t codepoint) const {
  if (is_control(codepoint)) return std::nullopt;
  if (std::optional<GlyphRef> glyph = find(codepoint)) return glyph;
  if (is_emoji(codepoint)) return GlyphRef{.codepoint = codepoint, .offset = 0, .width_px = 0, .is_combining = false};
  return find(kReplacementCodepoint);
}

}  // namespace ui_kit
