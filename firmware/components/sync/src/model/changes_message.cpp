#include "sync/model/changes_message.h"

#include <cmath>

#include "shared/model/json.h"

namespace server_sync {
namespace {

constexpr int64_t kMaxExactNumber = int64_t{1} << 53;  // a JSON number is a double

// A whole number in min…2^53, or nothing.
std::optional<int64_t> get_whole(const cJSON* object, const char* key, int64_t min) {
  const auto value = shared::get_json_number(object, key);
  if (!value || !(*value >= static_cast<double>(min) && *value <= static_cast<double>(kMaxExactNumber)) ||
      std::floor(*value) != *value) {
    return std::nullopt;
  }
  return static_cast<int64_t>(*value);
}

}  // namespace

std::optional<ChangesMessage> parse_changes_message(std::string_view text) {
  if (text.size() > kChangesMessageMaxBytes) return std::nullopt;
  const auto json = shared::parse_json(text);
  if (!json || !cJSON_IsObject(json->get())) return std::nullopt;
  const cJSON* object = json->get();
  if (shared::get_json_string(object, "type") != "changes") return std::nullopt;
  const auto change_no = get_whole(object, "change_no", 0);
  const auto server_time_ms = get_whole(object, "server_time_ms", 1);
  if (!change_no || !server_time_ms) return std::nullopt;
  return ChangesMessage{*change_no, *server_time_ms};
}

}  // namespace server_sync
