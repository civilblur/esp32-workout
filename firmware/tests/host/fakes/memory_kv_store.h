#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

#include "shared/port/kv_store.h"

// KvStore kept in memory; counts writes and erases so tests can check that nothing was written or erased.
class MemoryKvStore final : public shared::KvStore {
 public:
  shared::Result<std::string> read_string(std::string_view key) const override {
    const auto found = values_.find(key);
    if (found == values_.end()) return std::unexpected(shared::Error::not_found);
    return found->second;
  }
  shared::Result<void> write_string(std::string_view key, std::string_view value) override {
    values_[std::string{key}] = std::string{value};
    ++write_count_;
    ++key_write_counts_[std::string{key}];
    return {};
  }
  shared::Result<void> erase_key(std::string_view key) override {
    ++erase_count_;
    const auto found = values_.find(key);
    if (found != values_.end()) values_.erase(found);
    return {};
  }
  shared::Result<void> erase_all_keys() override {
    values_.clear();
    return {};
  }
  bool is_empty() const override { return values_.empty(); }
  const std::map<std::string, std::string, std::less<>>& get_values() const { return values_; }
  size_t get_write_count() const { return write_count_; }
  size_t get_erase_count() const { return erase_count_; }  // erase_key calls, a missing key's too
  size_t get_write_count(std::string_view key) const {
    const auto found = key_write_counts_.find(key);
    return found == key_write_counts_.end() ? 0 : found->second;
  }

 private:
  std::map<std::string, std::string, std::less<>> values_;
  size_t write_count_ = 0;
  size_t erase_count_ = 0;
  std::map<std::string, size_t, std::less<>> key_write_counts_;
};
