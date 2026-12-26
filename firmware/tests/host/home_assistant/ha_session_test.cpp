// Copied from esp32-music-display tests/host/home_assistant/ha_session_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/ha_session.h"

#include <doctest/doctest.h>

TEST_CASE("parse_token_response sets expiry from expires_in") {
  auto s = home_assistant::parse_token_response(
               R"({"access_token":"A","expires_in":1800,"refresh_token":"R","token_type":"Bearer"})",
               "http://h:8123", "caw", 1000)
               .value();
  CHECK(s.access_token == "A");
  CHECK(s.refresh_token == "R");
  CHECK(s.expires_at_s == 2800);
  CHECK(s.username == "caw");
}

TEST_CASE("parse_token_response rejects a response without tokens") {
  CHECK(home_assistant::parse_token_response(R"({"access_token":"A","expires_in":1800})", "http://h:8123", "caw",
                                             1000)
            .error() == shared::Error::protocol_invalid);
  CHECK(home_assistant::parse_token_response("oops", "http://h:8123", "caw", 1000).error() ==
        shared::Error::protocol_invalid);
}

TEST_CASE("apply_refresh_response keeps the refresh token") {
  home_assistant::HaSession s{"http://h:8123", "caw", "A", "R", 0};
  auto next =
      home_assistant::apply_refresh_response(s, R"({"access_token":"B","expires_in":1800,"token_type":"Bearer"})", 5000)
          .value();
  CHECK(next.access_token == "B");
  CHECK(next.refresh_token == "R");
  CHECK(next.expires_at_s == 6800);
}

TEST_CASE("is_access_token_stale uses a 60 s margin") {
  home_assistant::HaSession s{"", "", "A", "R", 2000};
  CHECK_FALSE(home_assistant::is_access_token_stale(s, 1939));
  CHECK(home_assistant::is_access_token_stale(s, 1940));
}

TEST_CASE("is_session_revoked only for Home Assistant's own refusal of the refresh token") {
  CHECK(home_assistant::is_session_revoked(400, R"({"error":"invalid_grant"})"));
  CHECK(home_assistant::is_session_revoked(403, R"({"error":"access_denied","error_description":"User is not active"})"));
  CHECK_FALSE(home_assistant::is_session_revoked(403, "<html>Forbidden</html>"));  // a proxy or an IP ban page
  CHECK_FALSE(home_assistant::is_session_revoked(401, ""));
  CHECK_FALSE(home_assistant::is_session_revoked(500, R"({"error":"invalid_grant"})"));
}

TEST_CASE("session record round-trips") {
  home_assistant::HaSession s{"http://h:8123", "caw", "A", "R", 42};
  auto back = home_assistant::parse_session_record(home_assistant::encode_session_record(s)).value();
  CHECK(back.ha_url == s.ha_url);
  CHECK(back.username == "caw");
  CHECK(back.access_token == "A");
  CHECK(back.refresh_token == "R");
  CHECK(back.expires_at_s == 42);
}

TEST_CASE("parse_session_record rejects a record without a refresh token") {
  CHECK(home_assistant::parse_session_record(R"({"ha_url":"http://h:8123"})").error() ==
        shared::Error::protocol_invalid);
}
