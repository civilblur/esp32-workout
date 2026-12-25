#pragma once
// A KvStore kept in memory, gone at the next start: the simulator's NVS namespaces (sim/sim_memory_kv_store.h). The
// device keeps every namespace in NVS (since Task 22 its radio is the real one).
#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "shared/port/kv_store.h"

namespace demo {

class MemoryKvStore final : public shared::KvStore {
 public:
  shared::Result<std::string> read_string(std::string_view key) const override {
    const auto found = values_.find(key);
    if (found == values_.end()) return std::unexpected(shared::Error::not_found);
    return found->second;
  }
  // Every write and erase refused (storage_failed), as a full or failing flash: the simulator's failed-save walk.
  void set_refusing(bool is_refusing) { is_refusing_ = is_refusing; }

  shared::Result<void> write_string(std::string_view key, std::string_view value) override {
    if (is_refusing_) return std::unexpected(shared::Error::storage_failed);
    values_[std::string(key)] = std::string(value);
    return {};
  }
  shared::Result<void> erase_key(std::string_view key) override {
    if (is_refusing_) return std::unexpected(shared::Error::storage_failed);
    const auto found = values_.find(key);
    if (found != values_.end()) values_.erase(found);
    return {};
  }
  shared::Result<void> erase_all_keys() override {
    if (is_refusing_) return std::unexpected(shared::Error::storage_failed);
    values_.clear();
    return {};
  }
  bool is_empty() const override { return values_.empty(); }
  // Everything held, for a check that nothing was written.
  const std::map<std::string, std::string, std::less<>>& get_values() const { return values_; }

 private:
  std::map<std::string, std::string, std::less<>> values_;
  bool is_refusing_ = false;
};

}  // namespace demo
