#pragma once
// A notify action's call (GLOSSARY "Notify action"; ruling R33): POST /api/services/notify/<name> {"message": …}. One
// place for the check that keeps an action's name from writing into the URL's path, used by the rest alarm
// (RestAlarmSender; the reminder's notifications are gone, owner 2026-12-28). The HTTP client logs the post as
// kNotifyLoggedPath (model/http_log.h).
#include <optional>
#include <string>
#include <string_view>

namespace home_assistant {

inline constexpr std::string_view kNotifyPath = "/api/services/notify/";

// "mobile_app_phone" for "notify.mobile_app_phone"; empty for none, another domain, or a name with anything but
// a-z, 0-9 and _ (it goes into the URL's path).
std::string get_notify_service(const std::optional<std::string>& notify_action);

// {"message":"Train today"}, the text JSON-escaped. Empty when memory ran out.
std::string encode_notify_body(std::string_view text);

}  // namespace home_assistant
