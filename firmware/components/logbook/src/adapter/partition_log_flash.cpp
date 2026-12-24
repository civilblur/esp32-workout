#include "partition_log_flash.h"

#include <algorithm>

#include "logbook/model/log_record.h"

namespace logbook {
namespace {

constexpr auto kLogSubtype = static_cast<esp_partition_subtype_t>(0x41);
// Reads go in pieces: the flash driver bounces a read into PSRAM (the logbook's memory) through an internal-RAM
// buffer as big as the read (docs/foundations/flash-and-crashes.md).
constexpr size_t kReadPieceBytes = 1024;

shared::Result<void> to_result(esp_err_t error) {
  if (error == ESP_OK) return {};
  return std::unexpected(shared::Error::storage_failed);
}

}  // namespace

size_t PartitionLogFlash::get_size() const { return partition_.size; }

shared::Result<void> PartitionLogFlash::read(size_t offset, std::span<uint8_t> out) const {
  for (size_t done = 0; done < out.size(); done += kReadPieceBytes) {
    const size_t piece = std::min(kReadPieceBytes, out.size() - done);
    if (auto read = to_result(esp_partition_read(&partition_, offset + done, out.data() + done, piece)); !read) {
      return read;
    }
  }
  return {};
}

shared::Result<void> PartitionLogFlash::write(size_t offset, std::span<const uint8_t> bytes) {
  return to_result(esp_partition_write(&partition_, offset, bytes.data(), bytes.size()));
}

shared::Result<void> PartitionLogFlash::erase_sector(size_t offset) {
  return to_result(esp_partition_erase_range(&partition_, offset, kSectorBytes));
}

const esp_partition_t* find_log_partition() {
  return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kLogSubtype, "log");
}

}  // namespace logbook
