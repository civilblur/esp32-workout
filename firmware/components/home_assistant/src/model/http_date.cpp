// Copied from esp32-music-display components/home_assistant/src/model/http_date.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/http_date.h"

#include <array>
#include <chrono>
#include <expected>
#include <string>

namespace home_assistant {

namespace {

constexpr std::array<std::string_view, 12> kMonthNames = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// The digits at [start, start + count) as a number; -1 when any isn't a digit.
int read_number(std::string_view text, std::size_t start, std::size_t count) {
  if (start + count > text.size()) return -1;
  int value = 0;
  for (std::size_t index = start; index < start + count; ++index) {
    const char digit = text[index];
    if (digit < '0' || digit > '9') return -1;
    value = value * 10 + (digit - '0');
  }
  return value;
}

}  // namespace

// "Sun, 16 Nov 2026 14:05:09 GMT": weekday (ignored), day, month, year, time, GMT.
shared::Result<int64_t> parse_http_date(std::string_view date_header) {
  const auto invalid = std::unexpected(shared::Error::protocol_invalid);
  if (date_header.size() != 29 || date_header.substr(3, 2) != ", " || !date_header.ends_with(" GMT")) return invalid;
  const int day = read_number(date_header, 5, 2);
  std::size_t month_index = 0;
  while (month_index < kMonthNames.size() && kMonthNames[month_index] != date_header.substr(8, 3)) ++month_index;
  const int year = read_number(date_header, 12, 4);
  const int hour = read_number(date_header, 17, 2);
  const int minute = read_number(date_header, 20, 2);
  const int second = read_number(date_header, 23, 2);
  if (day < 1 || month_index == kMonthNames.size() || year < 1970 || hour < 0 || hour > 23 || minute < 0 ||
      minute > 59 || second < 0 || second > 60 || date_header[11] != ' ' || date_header[16] != ' ' ||
      date_header[19] != ':' || date_header[22] != ':') {
    return invalid;
  }
  const std::chrono::year_month_day date{std::chrono::year{year}, std::chrono::month{static_cast<unsigned>(month_index + 1)},
                                         std::chrono::day{static_cast<unsigned>(day)}};
  if (!date.ok()) return invalid;
  const int64_t day_count = std::chrono::sys_days{date}.time_since_epoch().count();
  return day_count * 86'400 + hour * 3600 + minute * 60 + second;
}

int64_t to_server_now_ms(int64_t date_unix_s, int64_t round_trip_ms, int64_t since_headers_ms) {
  return date_unix_s * 1000 + 500 + round_trip_ms / 2 + since_headers_ms;
}

}  // namespace home_assistant
