#pragma once
// Stockholm local time from Unix seconds (CET/CEST), and the three time texts the app reads. Pure functions.
#include <cstdint>
#include <optional>
#include <string_view>

#include "calendar/date.h"

namespace local_time {

struct LocalDateTime {
  calendar::Date date;
  int32_t minute_of_day = 0;  // 0..1439
  int32_t second = 0;         // 0..59
};

// +1 h; +2 h from the last Sunday of March 01:00 UTC to the last Sunday of October 01:00 UTC.
LocalDateTime to_stockholm(int64_t unix_s);

// The instant of a Stockholm wall time. In the autumn double hour: the earlier instant, unless it is more than 10 min
// before near_unix_s. In the spring gap (a time that does not exist): the instant one hour later on the wall clock.
int64_t from_stockholm(const calendar::Date& date, int32_t minute_of_day, int32_t second, int64_t near_unix_s);

// "2026-12-05T17:58:00" (SL's zone-less Stockholm time; seconds optional).
std::optional<int64_t> parse_sl_local_time(std::string_view text, int64_t near_unix_s);
// "2026-12-05T16:54:12Z".
std::optional<int64_t> parse_utc_time(std::string_view text);
// "Sat, 05 Dec 2026 17:04:33 GMT"; a year past 2099 is rejected.
std::optional<int64_t> parse_http_date(std::string_view text);

}  // namespace local_time
