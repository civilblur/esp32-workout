#pragma once
// The event log's flash (the `log` partition on the device: logbook/adapter's PartitionLogFlash; tests: a NOR flash in
// memory). Offsets are from the partition's start. A write only clears bits: the logbook writes only erased bytes.
#include <cstddef>
#include <cstdint>
#include <span>

#include "shared/model/error.h"

namespace logbook {

class LogFlash {
 public:
  virtual ~LogFlash() = default;
  virtual size_t get_size() const = 0;  // a multiple of kSectorBytes
  virtual shared::Result<void> read(size_t offset, std::span<uint8_t> out) const = 0;
  virtual shared::Result<void> write(size_t offset, std::span<const uint8_t> bytes) = 0;
  virtual shared::Result<void> erase_sector(size_t offset) = 0;  // offset: a sector's start
};

}  // namespace logbook
