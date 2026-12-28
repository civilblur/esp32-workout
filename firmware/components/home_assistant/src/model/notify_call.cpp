// A notify action's call: see home_assistant/model/notify_call.h.
#include "home_assistant/model/notify_call.h"

#include "cJSON.h"
#include "shared/model/json.h"

namespace home_assistant {
namespace {

constexpr std::string_view kNotifyPrefix = "notify.";

bool is_service_char(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }

}  // namespace

std::string get_notify_service(const std::optional<std::string>& notify_action) {
  if (!notify_action || !notify_action->starts_with(kNotifyPrefix)) return {};
  const std::string_view name = std::string_view(*notify_action).substr(kNotifyPrefix.size());
  if (name.empty()) return {};
  for (const char c : name) {
    if (!is_service_char(c)) return {};
  }
  return std::string(name);
}

std::string encode_notify_body(std::string_view text) {
  shared::Json root{cJSON_CreateObject()};
  if (!root) return {};
  if (cJSON_AddStringToObject(root.get(), "message", std::string(text).c_str()) == nullptr) return {};
  return shared::to_json_text(*root);
}

}  // namespace home_assistant
