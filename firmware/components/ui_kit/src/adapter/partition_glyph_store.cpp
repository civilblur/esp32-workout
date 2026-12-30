#include "ui_kit/adapter/partition_glyph_store.h"

#include "esp_log.h"

namespace ui_kit {
namespace {

constexpr const char* kLogTag = "ui_kit";
// The `fonts` partition's subtype in partitions.csv (a custom data subtype).
constexpr auto kFontsPartitionSubtype = static_cast<esp_partition_subtype_t>(0x40);

}  // namespace

PartitionGlyphStore::PartitionGlyphStore()
    : partition_(esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kFontsPartitionSubtype, "fonts")) {
  if (partition_ == nullptr) ESP_LOGW(kLogTag, "no fonts partition: CJK in media metadata shows boxes");
}

bool PartitionGlyphStore::read_glyph_bytes(uint32_t offset, std::span<uint8_t> bytes) const {
  return partition_ != nullptr && offset + uint64_t{bytes.size()} <= partition_->size &&
         esp_partition_read(partition_, offset, bytes.data(), bytes.size()) == ESP_OK;
}

}  // namespace ui_kit
