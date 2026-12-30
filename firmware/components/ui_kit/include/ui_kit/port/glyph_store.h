#pragma once
// Where the CJK fallback's glyph table (ui_kit/model/glyph_table.h) is kept: the device's `fonts` flash partition
// (ui_kit/adapter/partition_glyph_store.h), the simulator's .bin file. Read from the LVGL drawing, a few bytes at a time.
#include <cstdint>
#include <span>

namespace ui_kit {

class GlyphStore {
 public:
  virtual ~GlyphStore() = default;
  // Fills bytes from offset on; false when the store is missing or the read fails or runs past its end.
  virtual bool read_glyph_bytes(uint32_t offset, std::span<uint8_t> bytes) const = 0;
};

}  // namespace ui_kit
