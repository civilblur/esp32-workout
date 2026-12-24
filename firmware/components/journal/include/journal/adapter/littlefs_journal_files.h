#pragma once
// The journal's folder on the mounted LittleFS (journal/adapter/journal_partition.h), with POSIX calls. Device only.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "journal/port/journal_files.h"

namespace journal {

class LittlefsJournalFiles final : public JournalFiles {
 public:
  shared::Result<std::vector<std::string>> list_files() const override;
  shared::Result<std::string> read_file(std::string_view name) const override;
  shared::Result<void> append_and_sync(std::string_view name, std::string_view bytes) override;
  shared::Result<void> truncate_file(std::string_view name, size_t size) override;
  shared::Result<void> replace_file(std::string_view name, std::string_view bytes) override;
  shared::Result<int64_t> get_free_bytes() const override;
  shared::Result<int64_t> get_total_bytes() const override;
};

}  // namespace journal
