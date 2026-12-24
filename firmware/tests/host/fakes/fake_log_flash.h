#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "logbook/model/log_record.h"
#include "logbook/port/log_flash.h"

// NOR flash in memory: erased bytes read 0xFF, a write can only clear bits (it ANDs), an erase sets a whole 4 KB sector
// back to 0xFF. Counts writes and erases per sector, notes a write over bytes that were not erased (a logbook bug), and
// can tear the next write as a power cut would: only its first bytes land, the next one half-programmed.
class FakeLogFlash final : public logbook::LogFlash {
 public:
  explicit FakeLogFlash(size_t sector_count)
      : bytes_(sector_count * logbook::kSectorBytes, 0xFF), erase_counts_(sector_count, 0) {}

  size_t get_size() const override { return bytes_.size(); }

  shared::Result<void> read(size_t offset, std::span<uint8_t> out) const override {
    if (offset + out.size() > bytes_.size()) return std::unexpected(shared::Error::input_invalid);
    std::copy_n(bytes_.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
    return {};
  }

  shared::Result<void> write(size_t offset, std::span<const uint8_t> data) override {
    if (offset + data.size() > bytes_.size()) return std::unexpected(shared::Error::input_invalid);
    ++write_count_;
    size_t landed = data.size();
    if (tear_after_) landed = std::min(*tear_after_, data.size());
    for (size_t index = 0; index < landed; ++index) {
      if (bytes_[offset + index] != 0xFF) has_overwrite_ = true;
      bytes_[offset + index] &= data[index];
    }
    if (tear_after_) {
      tear_after_.reset();
      if (landed < data.size()) bytes_[offset + landed] &= static_cast<uint8_t>(data[landed] | 0xF0);  // half
      return std::unexpected(shared::Error::storage_failed);
    }
    return {};
  }

  shared::Result<void> erase_sector(size_t offset) override {
    if (offset % logbook::kSectorBytes != 0 || offset >= bytes_.size()) return std::unexpected(shared::Error::input_invalid);
    std::fill_n(bytes_.begin() + static_cast<std::ptrdiff_t>(offset), logbook::kSectorBytes, 0xFF);
    ++erase_counts_[offset / logbook::kSectorBytes];
    return {};
  }

  void tear_next_write_after(size_t landed_bytes) { tear_after_ = landed_bytes; }
  size_t get_write_count() const { return write_count_; }
  int32_t get_max_erase_count() const { return *std::ranges::max_element(erase_counts_); }
  bool has_overwrite() const { return has_overwrite_; }
  const std::vector<uint8_t>& get_bytes() const { return bytes_; }

 private:
  std::vector<uint8_t> bytes_;
  std::vector<int32_t> erase_counts_;
  size_t write_count_ = 0;
  std::optional<size_t> tear_after_;
  bool has_overwrite_ = false;
};
