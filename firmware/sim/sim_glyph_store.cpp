#include "sim_glyph_store.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

#include "ui_kit/cjk_font.h"

namespace sim {

FileGlyphStore::FileGlyphStore(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  table_.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

bool FileGlyphStore::read_glyph_bytes(uint32_t offset, std::span<uint8_t> bytes) const {
  if (offset + uint64_t{bytes.size()} > table_.size()) return false;
  std::memcpy(bytes.data(), table_.data() + offset, bytes.size());
  return true;
}

void start_sim_cjk_font() {
  static const FileGlyphStore store(SIM_CJK_TABLE_PATH);
  if (!ui_kit::start_cjk_font(store)) std::fprintf(stderr, "cjk font: %s not started\n", SIM_CJK_TABLE_PATH);
}

}  // namespace sim
