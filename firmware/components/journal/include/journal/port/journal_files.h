#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "shared/model/error.h"

namespace journal {

// The file system's size and what of it is still free, in bytes.
struct Usage {
  int64_t total_bytes = 0;
  int64_t free_bytes = 0;
};

// The journal's one folder; names are without a path.
class JournalFiles {
 public:
  virtual ~JournalFiles() = default;
  virtual shared::Result<std::vector<std::string>> list_files() const = 0;
  virtual shared::Result<std::string> read_file(std::string_view name) const = 0;
  // Appends (creating the file); ok means the bytes are on flash. After an error part of them may be in the file.
  virtual shared::Result<void> append_and_sync(std::string_view name, std::string_view bytes) = 0;
  // Cuts the file to at most `size` bytes. not_found when there is no such file.
  virtual shared::Result<void> truncate_file(std::string_view name, size_t size) = 0;
  // Writes a temporary file, syncs it and renames it over `name`: the old content or the new, never a mix.
  virtual shared::Result<void> replace_file(std::string_view name, std::string_view bytes) = 0;
  virtual shared::Result<Usage> get_usage() const = 0;  // both from one read: on the device it walks the blocks
};

}  // namespace journal
