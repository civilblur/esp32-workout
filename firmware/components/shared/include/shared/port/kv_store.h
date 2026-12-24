#pragma once

#include <string>
#include <string_view>

#include "shared/model/error.h"

namespace shared {

// Persistent key/value strings in one namespace (on the device: one NVS namespace per slice).
class KvStore {
 public:
  virtual ~KvStore() = default;
  virtual Result<std::string> read_string(std::string_view key) const = 0;  // not_found when absent
  virtual Result<void> write_string(std::string_view key, std::string_view value) = 0;
  virtual Result<void> erase_key(std::string_view key) = 0;  // ok when already absent
  virtual Result<void> erase_all_keys() = 0;
  // True when the namespace surely holds no key (erase_all_keys would change nothing); false when it holds some or
  // the store can't tell.
  virtual bool is_empty() const { return false; }
};

}  // namespace shared
