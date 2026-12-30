#pragma once
// The CJK fallback's glyph table for the simulator: the .bin the device flashes to its `fonts` partition
// (SIM_CJK_TABLE_PATH, components/ui_kit/src/ui/fonts/font_cjk.bin), read whole into memory.
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ui_kit/port/glyph_store.h"

namespace sim {

class FileGlyphStore : public ui_kit::GlyphStore {
 public:
  explicit FileGlyphStore(const std::string& path);
  bool read_glyph_bytes(uint32_t offset, std::span<uint8_t> bytes) const override;

 private:
  std::vector<uint8_t> table_;
};

// Starts the CJK fallback from the table file, as the device does before its first screen (after lv_init); a failure
// is printed and the fallback then draws LVGL's boxes.
void start_sim_cjk_font();

}  // namespace sim
