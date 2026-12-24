#pragma once
// LogFlash on the `log` partition (esp_partition). Inside logbook/adapter.
#include "esp_partition.h"
#include "logbook/port/log_flash.h"

namespace logbook {

class PartitionLogFlash final : public LogFlash {
 public:
  explicit PartitionLogFlash(const esp_partition_t& partition) : partition_(partition) {}

  size_t get_size() const override;
  shared::Result<void> read(size_t offset, std::span<uint8_t> out) const override;
  shared::Result<void> write(size_t offset, std::span<const uint8_t> bytes) override;
  shared::Result<void> erase_sector(size_t offset) override;

 private:
  const esp_partition_t& partition_;
};

// The `log` partition (data, subtype 0x41); nullptr when the flashed partition table has none.
const esp_partition_t* find_log_partition();

}  // namespace logbook
