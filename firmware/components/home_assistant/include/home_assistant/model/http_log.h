#pragma once
// What the HTTP client logs for a request (adapter/esp_http_client_adapter.cpp, ESP_LOGI on the ha_http worker): the
// path only, never the host or the query; a request's log_path instead when it has one. A path that holds something
// personal sets it, as a notify action's name (mobile_app_<the owner's phone>) does.
#include <string>
#include <string_view>

#include "home_assistant/port/http_client.h"

namespace home_assistant {

// The log path of POST /api/services/notify/<name> (the rest alarm's Notify, home_assistant::RestAlarmSender).
inline constexpr std::string_view kNotifyLoggedPath = "/api/services/notify/<redacted>";

// The request's log_path when set; else its URL's path without the host and the query ("" without a path).
std::string get_logged_path(const HttpRequest& request);

}  // namespace home_assistant
