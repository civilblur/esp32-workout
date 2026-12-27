// Copied from esp32-music-display tests/host/home_assistant/http_date_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/http_date.h"

#include <doctest/doctest.h>

TEST_CASE("parse_http_date reads an IMF-fixdate Date header as Unix seconds") {
  using home_assistant::parse_http_date;
  CHECK(*parse_http_date("Thu, 01 Jan 1970 00:00:00 GMT") == 0);
  CHECK(*parse_http_date("Mon, 16 Nov 2026 14:05:09 GMT") == 1'794'837'909);
  CHECK_FALSE(parse_http_date(""));
  CHECK_FALSE(parse_http_date("Mon, 16 Foo 2026 14:05:09 GMT"));
  CHECK_FALSE(parse_http_date("Mon, 31 Feb 2026 14:05:09 GMT"));
  CHECK_FALSE(parse_http_date("Monday, 16-Nov-26 14:05:09 GMT"));
}

TEST_CASE("to_server_now_ms adds the middle of the second, half the round trip and the time since") {
  CHECK(home_assistant::to_server_now_ms(100, 200, 50) == 100'000 + 500 + 100 + 50);
}
