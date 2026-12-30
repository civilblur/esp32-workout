#pragma once
// The CJK fallback's glyph table (tools/make_cjk_font.py → components/ui_kit/src/ui/fonts/font_cjk.bin → the device's
// `fonts` partition; the simulator reads the .bin): a header, an index of blocks and their masks, then GNU Unifont's
// 1 bpp glyph bitmaps, 16 px tall, 8 or 16 px wide. Only the index (about 8 KB) is kept in memory; a glyph's bitmap
// is read when it is drawn (ui_kit/cjk_font.h).
//
// Pure: parses and looks up, never reads the store itself, never allocates; the caller owns the index bytes.
// After esp32-music-display's ui_kit/model/unifont_table.h (its run index would be 77 KB for these scattered Han).
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ui_kit {

inline constexpr int32_t kGlyphCellPx = 16;          // every glyph is 16 px tall, 8 or 16 px wide
inline constexpr size_t kGlyphTableHeaderBytes = 24;  // "CJKT", version, block count, mask bytes, bitmap bytes, id
inline constexpr size_t kGlyphBlockBytes = 16;        // one block in the index
inline constexpr size_t kGlyphMaxBytes = 32;          // a 16 × 16 glyph
inline constexpr uint32_t kReplacementCodepoint = 0xFFFD;  // what a character in no font draws

struct GlyphTableHeader {
  uint32_t block_count = 0;
  uint32_t mask_bytes = 0;
  uint32_t bitmap_bytes = 0;
  uint32_t table_id = 0;  // the first four bytes of the SHA-256 of everything after the header (ui_kit/cjk_table_id.h)
};

// A glyph found in the table.
struct GlyphRef {
  uint32_t codepoint = 0;
  uint32_t offset = 0;        // where its bitmap starts, from the table's first byte
  uint8_t width_px = 0;       // 8 or 16; 0 = zero-width, draws nothing (zero-width space, variation selectors)
  bool is_combining = false;  // a nonspacing mark (a kana voicing mark), drawn over the character before it
};

// The header, or nothing when bytes are not a version 2 table or its counts cannot be right.
std::optional<GlyphTableHeader> parse_glyph_table_header(std::span<const uint8_t> bytes);

// How many bytes follow the header before the bitmaps: the blocks, then the masks. Read that many from
// kGlyphTableHeaderBytes on and hand them to GlyphIndex::make.
size_t get_glyph_index_bytes(const GlyphTableHeader& header);

// The whole table's size: header, index and bitmaps.
uint64_t get_glyph_table_bytes(const GlyphTableHeader& header);

// A glyph's bitmap size: 16 rows of 1 or 2 bytes (0 for a zero-width glyph).
size_t get_glyph_bytes(uint8_t width_px);

// The table's index, a view of bytes the caller keeps alive (on the device, PSRAM).
class GlyphIndex {
 public:
  // Nothing when index_bytes (get_glyph_index_bytes long) are not a sound index: unsorted or overlapping blocks, a
  // width other than 0, 8 or 16, a mask outside the table, a mask word's count that is not the sum of the words before
  // it, or a glyph outside the bitmaps.
  static std::optional<GlyphIndex> make(const GlyphTableHeader& header, std::span<const uint8_t> index_bytes);

  // codepoint's glyph, or nothing when the table lacks it.
  std::optional<GlyphRef> find(uint32_t codepoint) const;

  // What codepoint shows: its glyph; else for an emoji beyond the first plane (U+1F000–U+1FAFF, the flag tags
  // U+E0000–U+E007F) a zero-width glyph that draws nothing (decoration, UX review 2026-12-29: a sign there says nothing);
  // else the replacement character's (U+FFFD). Nothing for a control character (U+0000–U+001F, U+007F–U+009F: never
  // drawn) or when the table lacks U+FFFD too.
  std::optional<GlyphRef> find_shown(uint32_t codepoint) const;

  size_t get_glyph_count() const { return glyph_count_; }

 private:
  GlyphIndex(const GlyphTableHeader& header, std::span<const uint8_t> index_bytes, size_t glyph_count)
      : header_(header), bytes_(index_bytes), glyph_count_(glyph_count) {}
  GlyphTableHeader header_;
  std::span<const uint8_t> bytes_;
  size_t glyph_count_ = 0;
};

}  // namespace ui_kit
