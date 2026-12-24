#include <doctest/doctest.h>

#include "calendar/date.h"
#include "local_time/model/stockholm_time.h"

using namespace local_time;

namespace {
int64_t utc(int y, int m, int d, int h, int min) {
  return static_cast<int64_t>(calendar::to_day_number({y, m, d})) * 86400 + h * 3600 + min * 60;
}
}  // namespace

TEST_CASE("winter is UTC+1, summer UTC+2") {
  CHECK(to_stockholm(utc(2026, 12, 5, 16, 58)).minute_of_day == 17 * 60 + 58);
  CHECK(to_stockholm(utc(2026, 6, 19, 5, 30)).minute_of_day == 7 * 60 + 30);
}

TEST_CASE("spring forward at 01:00 UTC on 29 March 2026") {
  CHECK(to_stockholm(utc(2026, 3, 29, 0, 59)).minute_of_day == 1 * 60 + 59);
  CHECK(to_stockholm(utc(2026, 3, 29, 1, 0)).minute_of_day == 3 * 60);
}

TEST_CASE("autumn back at 01:00 UTC on 25 October 2026") {
  CHECK(to_stockholm(utc(2026, 10, 25, 0, 59)).minute_of_day == 2 * 60 + 59);
  CHECK(to_stockholm(utc(2026, 10, 25, 1, 0)).minute_of_day == 2 * 60);
}

TEST_CASE("date rolls over at local midnight") {
  const auto t = to_stockholm(utc(2026, 12, 31, 23, 30));
  CHECK(t.date == calendar::Date{2027, 1, 1});
  CHECK(t.minute_of_day == 30);
  CHECK(to_stockholm(utc(2026, 12, 5, 16, 58) + 7).second == 7);
}

TEST_CASE("spring gap moves forward") {
  CHECK(from_stockholm({2026, 3, 29}, 2 * 60 + 30, 0, utc(2026, 3, 29, 0, 0)) == utc(2026, 3, 29, 1, 30));
}

TEST_CASE("ambiguous autumn hour picks the instant near now") {
  CHECK(from_stockholm({2026, 10, 25}, 2 * 60 + 30, 0, utc(2026, 10, 25, 0, 40)) == utc(2026, 10, 25, 0, 30));
  CHECK(from_stockholm({2026, 10, 25}, 2 * 60 + 30, 0, utc(2026, 10, 25, 2, 15)) == utc(2026, 10, 25, 1, 30));
}

TEST_CASE("the repeated hour: a forward window around now") {
  const int64_t sl_now_0100 = utc(2026, 10, 25, 1, 0);
  CHECK(parse_sl_local_time("2026-10-25T02:45:00", sl_now_0100) == utc(2026, 10, 25, 1, 45));
  CHECK(parse_sl_local_time("2026-10-25T02:45:00", utc(2026, 10, 25, 0, 40)) == utc(2026, 10, 25, 0, 45));
  CHECK(parse_sl_local_time("2026-10-25T02:45:00", utc(2026, 10, 25, 0, 50)) == utc(2026, 10, 25, 0, 45));
}

TEST_CASE("2027 switches on 28 March and 31 October") {
  CHECK(to_stockholm(utc(2027, 3, 28, 0, 59)).minute_of_day == 1 * 60 + 59);
  CHECK(to_stockholm(utc(2027, 3, 28, 1, 0)).minute_of_day == 3 * 60);
  CHECK(to_stockholm(utc(2027, 3, 27, 12, 0)).minute_of_day == 13 * 60);
  CHECK(to_stockholm(utc(2027, 10, 31, 0, 59)).minute_of_day == 2 * 60 + 59);
  CHECK(to_stockholm(utc(2027, 10, 31, 1, 0)).minute_of_day == 2 * 60);
  CHECK(from_stockholm({2027, 3, 28}, 2 * 60 + 30, 0, 0) == utc(2027, 3, 28, 1, 30));
  CHECK(from_stockholm({2027, 10, 31}, 2 * 60 + 30, 0, utc(2027, 10, 31, 0, 40)) == utc(2027, 10, 31, 0, 30));
}

TEST_CASE("ordinary local times round-trip") {
  CHECK(from_stockholm({2026, 12, 5}, 17 * 60 + 58, 0, 0) == utc(2026, 12, 5, 16, 58));
  CHECK(from_stockholm({2026, 6, 19}, 7 * 60 + 30, 0, 0) == utc(2026, 6, 19, 5, 30));
}

TEST_CASE("SL local, UTC and HTTP texts") {
  CHECK(parse_sl_local_time("2026-12-05T17:58:00", utc(2026, 12, 5, 16, 0)) == utc(2026, 12, 5, 16, 58));
  CHECK(parse_utc_time("2026-12-05T16:54:12Z") == utc(2026, 12, 5, 16, 54) + 12);
  CHECK(parse_http_date("Sat, 05 Dec 2026 17:04:33 GMT") == utc(2026, 12, 5, 17, 4) + 33);
  CHECK(parse_sl_local_time("garbage", 0) == std::nullopt);
}

TEST_CASE("malformed texts are rejected") {
  CHECK(parse_sl_local_time("2026-12-05T17:58:00Z", 0) == std::nullopt);
  CHECK(parse_sl_local_time("2026-13-05T17:58:00", 0) == std::nullopt);
  CHECK(parse_sl_local_time("2026-12-05T25:58:00", 0) == std::nullopt);
  CHECK(parse_utc_time("2026-12-05T16:54:12") == std::nullopt);
  CHECK(parse_utc_time("") == std::nullopt);
  CHECK(parse_http_date("Sat, 05 Dec 2026 17:04:33 UTC") == std::nullopt);
  CHECK(parse_http_date("Sat, 05 Foo 2026 17:04:33 GMT") == std::nullopt);
  CHECK(parse_http_date("Sat, 31 Feb 2026 17:04:33 GMT") == std::nullopt);
  CHECK(parse_http_date("Fri, 01 Jan 2100 00:00:00 GMT") == std::nullopt);
  CHECK(parse_http_date("Sat, 05 Dec 9999 17:04:33 GMT") == std::nullopt);
  CHECK(parse_http_date("Thu, 31 Dec 2099 23:59:59 GMT").has_value());
}
