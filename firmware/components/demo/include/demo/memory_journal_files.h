#pragma once
// The journal's folder in memory, gone at the next start (simulator, host tests), with the faults of real flash.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "journal/port/journal_files.h"

namespace demo {

class MemoryJournalFiles final : public journal::JournalFiles {
 public:
  shared::Result<std::vector<std::string>> list_files() const override;
  shared::Result<std::string> read_file(std::string_view name) const override;
  shared::Result<void> append_and_sync(std::string_view name, std::string_view bytes) override;
  shared::Result<void> truncate_file(std::string_view name, size_t size) override;
  shared::Result<void> replace_file(std::string_view name, std::string_view bytes) override;
  shared::Result<journal::Usage> get_usage() const override;

  void set_capacity(int64_t bytes) { capacity_ = bytes; }
  void set_failing(bool is_failing) { is_failing_ = is_failing; }  // every write is storage_failed
  void set_failing_after(size_t bytes) { failing_after_ = bytes; }  // the next append keeps this much, then fails
  void set_truncate_failing(bool is_failing) { is_truncate_failing_ = is_failing; }
  void set_unreadable(bool is_unreadable) { is_unreadable_ = is_unreadable; }  // list_files and read_file fail
  void cut_file(std::string_view name, size_t size);  // a power cut: keeps the first `size` bytes
  int32_t get_usage_read_count() const { return usage_read_count_; }
  int32_t get_read_count() const { return read_count_; }  // read_file calls on month files so far

 private:
  int64_t get_used_bytes() const;

  std::map<std::string, std::string, std::less<>> files_;
  int64_t capacity_ = 4 * 1024 * 1024;  // the journal partition
  mutable int32_t usage_read_count_ = 0;
  std::optional<size_t> failing_after_;
  mutable int32_t read_count_ = 0;
  bool is_failing_ = false;
  bool is_truncate_failing_ = false;
  bool is_unreadable_ = false;
};

}  // namespace demo
