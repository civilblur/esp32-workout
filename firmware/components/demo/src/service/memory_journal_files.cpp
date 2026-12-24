#include "demo/memory_journal_files.h"

#include <algorithm>

namespace demo {
namespace {

std::unexpected<shared::Error> failed() { return std::unexpected(shared::Error::storage_failed); }

}  // namespace

shared::Result<std::vector<std::string>> MemoryJournalFiles::list_files() const {
  if (is_unreadable_) return failed();
  std::vector<std::string> names;
  for (const auto& [name, bytes] : files_) names.push_back(name);
  return names;
}

shared::Result<std::string> MemoryJournalFiles::read_file(std::string_view name) const {
  if (name.ends_with(".jl")) ++read_count_;
  if (is_unreadable_) return failed();
  const auto found = files_.find(name);
  if (found == files_.end()) return std::unexpected(shared::Error::not_found);
  return found->second;
}

shared::Result<void> MemoryJournalFiles::append_and_sync(std::string_view name, std::string_view bytes) {
  if (is_failing_) return failed();
  if (failing_after_) {
    files_[std::string(name)] += bytes.substr(0, *failing_after_);
    failing_after_.reset();
    return failed();
  }
  if (get_used_bytes() + static_cast<int64_t>(bytes.size()) > capacity_) return failed();
  files_[std::string(name)] += bytes;
  return {};
}

shared::Result<void> MemoryJournalFiles::truncate_file(std::string_view name, size_t size) {
  const auto found = files_.find(name);
  if (found == files_.end()) return std::unexpected(shared::Error::not_found);
  if (is_failing_ || is_truncate_failing_) return failed();
  cut_file(name, size);
  return {};
}

shared::Result<void> MemoryJournalFiles::replace_file(std::string_view name, std::string_view bytes) {
  if (is_failing_) return failed();
  files_[std::string(name)] = std::string(bytes);
  return {};
}

shared::Result<journal::Usage> MemoryJournalFiles::get_usage() const {
  ++usage_read_count_;
  return journal::Usage{.total_bytes = capacity_, .free_bytes = std::max<int64_t>(capacity_ - get_used_bytes(), 0)};
}

void MemoryJournalFiles::cut_file(std::string_view name, size_t size) {
  const auto found = files_.find(name);
  if (found != files_.end() && size < found->second.size()) found->second.resize(size);
}

int64_t MemoryJournalFiles::get_used_bytes() const {
  int64_t used = 0;
  for (const auto& [name, bytes] : files_) used += static_cast<int64_t>(bytes.size());
  return used;
}

}  // namespace demo
