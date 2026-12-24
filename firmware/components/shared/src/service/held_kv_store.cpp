#include "shared/service/held_kv_store.h"

#include <expected>

namespace shared {

void WriteHold::set(HoldReason reason, bool is_on) {
  if (is_on) {
    reasons_ |= static_cast<uint32_t>(reason);
  } else {
    reasons_ &= ~static_cast<uint32_t>(reason);
  }
}

void WriteHold::note(std::string_view name_space, std::string_view key, std::string_view what) const {
  if (!log) return;
  std::string line = "test hold: ";
  line += name_space;
  line += "/";
  line += key;
  line += " not ";
  line += what;
  log(line);
}

Result<void> HeldKvStore::write_string(std::string_view key, std::string_view value) {
  if (!hold_.is_on()) return inner_.write_string(key, value);
  hold_.note(name_space_, key, "written");
  return std::unexpected(Error::unsupported);
}

Result<void> HeldKvStore::erase_key(std::string_view key) {
  if (!hold_.is_on()) return inner_.erase_key(key);
  hold_.note(name_space_, key, "erased");
  return std::unexpected(Error::unsupported);
}

Result<void> HeldKvStore::erase_all_keys() {
  if (!hold_.is_on()) return inner_.erase_all_keys();
  hold_.note(name_space_, "*", "erased");
  return std::unexpected(Error::unsupported);
}

}  // namespace shared
