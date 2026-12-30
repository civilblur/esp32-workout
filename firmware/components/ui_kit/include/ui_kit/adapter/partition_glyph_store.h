#pragma once
// The CJK fallback's glyph table in the `fonts` flash partition (partitions.csv; written by the normal flash), read with
// esp_partition_read: nothing of it is mapped or copied into RAM or PSRAM but the index (ui_kit/cjk_font.h).
// After esp32-music-display's ui_kit/adapter/partition_unifont_store.h.
#include "esp_partition.h"
#include "ui_kit/port/glyph_store.h"

namespace ui_kit {

class PartitionGlyphStore : public GlyphStore {
 public:
  PartitionGlyphStore();
  bool read_glyph_bytes(uint32_t offset, std::span<uint8_t> bytes) const override;

 private:
  const esp_partition_t* partition_ = nullptr;  // nullptr when the partition table has no `fonts`
};

}  // namespace ui_kit
