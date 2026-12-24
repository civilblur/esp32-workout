#include "shared/service/store_guard.h"

#include "shared/model/json.h"

namespace shared {

bool has_newer_version(std::string_view text, int known_version) {
  const auto root = parse_json(text);
  if (!root || !cJSON_IsObject(root->get())) return false;
  const auto version = get_json_number(root->get(), "v");
  return version && *version > known_version;
}

Result<void> write_if_changed(KvStore& store, bool& is_read_only, std::string_view key, std::string_view value,
                              int known_version) {
  if (is_read_only) return std::unexpected(Error::unsupported);
  if (value.size() > kMaxStoreValueBytes) return std::unexpected(Error::too_large);
  const auto current = store.read_string(key);
  if (current && *current == value) return {};
  if (current && has_newer_version(*current, known_version)) {  // never overwrite what this firmware cannot read
    is_read_only = true;
    return std::unexpected(Error::newer_format);
  }
  return store.write_string(key, value);
}

}  // namespace shared
