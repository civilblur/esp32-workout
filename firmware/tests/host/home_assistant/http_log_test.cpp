// home_assistant/model/http_log.h: the path the HTTP client logs for a request (on the device, ESP_LOGI on the ha_http
// worker). A notify action's name (mobile_app_<the owner's phone>) is personal: it never reaches the log.
#include "home_assistant/model/http_log.h"

#include <doctest/doctest.h>

#include <string>

using home_assistant::get_logged_path;
using home_assistant::HttpMethod;
using home_assistant::HttpRequest;

TEST_CASE("http_log: the path without the host or the query") {
  CHECK(get_logged_path({.url = "http://192.168.1.20:8123/api/states?x=1"}) == "/api/states");
  CHECK(get_logged_path({.url = "https://ha.example:8123/auth/token"}) == "/auth/token");
  CHECK(get_logged_path({.url = "http://192.168.1.20:8123"}).empty());
}

TEST_CASE("http_log: a request's log path is logged instead: a planted notify service name never shows") {
  const HttpRequest request{.method = HttpMethod::post,
                            .url = "http://192.168.1.20:8123/api/services/notify/mobile_app_annas_iphone",
                            .log_path = std::string(home_assistant::kNotifyLoggedPath)};
  const std::string logged = get_logged_path(request);
  CHECK(logged == "/api/services/notify/<redacted>");
  CHECK(logged.find("annas") == std::string::npos);
  CHECK(logged.find("mobile_app") == std::string::npos);
}
