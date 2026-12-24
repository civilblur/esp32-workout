#include "local_time/model/stockholm_time.h"

#include <array>

namespace local_time {
namespace {

constexpr int64_t kDay = 86400;

int64_t floor_div(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
  return q;
}

int64_t utc_instant(const calendar::Date& date, int32_t hour) {
  return static_cast<int64_t>(calendar::to_day_number(date)) * kDay + hour * 3600;
}

int32_t last_sunday(int32_t year, int32_t month) {
  const int32_t last = calendar::get_days_in_month(year, month);
  return last - (calendar::get_weekday_mon0({year, month, last}) + 1) % 7;
}

bool is_summer_time(int64_t unix_s) {
  const int32_t year = calendar::from_day_number(static_cast<int32_t>(floor_div(unix_s, kDay))).year;
  const int64_t start = utc_instant({year, 3, last_sunday(year, 3)}, 1);
  const int64_t end = utc_instant({year, 10, last_sunday(year, 10)}, 1);
  return unix_s >= start && unix_s < end;
}

// Reads exactly `digits` digits at text[pos], advancing pos.
std::optional<int32_t> read_number(std::string_view text, size_t& pos, size_t digits) {
  if (pos + digits > text.size()) return std::nullopt;
  int32_t value = 0;
  for (size_t i = 0; i < digits; ++i) {
    const char c = text[pos + i];
    if (c < '0' || c > '9') return std::nullopt;
    value = value * 10 + (c - '0');
  }
  pos += digits;
  return value;
}

bool read_char(std::string_view text, size_t& pos, char expected) {
  if (pos >= text.size() || text[pos] != expected) return false;
  ++pos;
  return true;
}

struct Parts {
  calendar::Date date;
  int32_t minute_of_day = 0;
  int32_t second = 0;
};

std::optional<int64_t> to_utc_unix(const Parts& p) {
  if (!calendar::is_valid(p.date)) return std::nullopt;
  return static_cast<int64_t>(calendar::to_day_number(p.date)) * kDay + p.minute_of_day * 60 + p.second;
}

// "YYYY-MM-DDTHH:MM[:SS]", pos left after it.
std::optional<Parts> read_iso(std::string_view text, size_t& pos) {
  Parts p;
  const auto year = read_number(text, pos, 4);
  if (!year || !read_char(text, pos, '-')) return std::nullopt;
  const auto month = read_number(text, pos, 2);
  if (!month || !read_char(text, pos, '-')) return std::nullopt;
  const auto day = read_number(text, pos, 2);
  if (!day || !read_char(text, pos, 'T')) return std::nullopt;
  const auto hour = read_number(text, pos, 2);
  if (!hour || !read_char(text, pos, ':')) return std::nullopt;
  const auto minute = read_number(text, pos, 2);
  if (!minute) return std::nullopt;
  int32_t second = 0;
  if (pos < text.size() && text[pos] == ':') {
    ++pos;
    const auto s = read_number(text, pos, 2);
    if (!s) return std::nullopt;
    second = *s;
  }
  if (*hour > 23 || *minute > 59 || second > 59) return std::nullopt;
  p.date = {*year, *month, *day};
  p.minute_of_day = *hour * 60 + *minute;
  p.second = second;
  if (!calendar::is_valid(p.date)) return std::nullopt;
  return p;
}

}  // namespace

LocalDateTime to_stockholm(int64_t unix_s) {
  const int64_t local = unix_s + (is_summer_time(unix_s) ? 7200 : 3600);
  const int64_t day = floor_div(local, kDay);
  const int64_t in_day = local - day * kDay;
  LocalDateTime result;
  result.date = calendar::from_day_number(static_cast<int32_t>(day));
  result.minute_of_day = static_cast<int32_t>(in_day / 60);
  result.second = static_cast<int32_t>(in_day % 60);
  return result;
}

int64_t from_stockholm(const calendar::Date& date, int32_t minute_of_day, int32_t second, int64_t near_unix_s) {
  const int64_t wall = static_cast<int64_t>(calendar::to_day_number(date)) * kDay + minute_of_day * 60 + second;
  const int64_t as_summer = wall - 7200;
  const int64_t as_winter = wall - 3600;
  const bool summer_ok = is_summer_time(as_summer);
  const bool winter_ok = !is_summer_time(as_winter);
  if (summer_ok && winter_ok) return as_summer < near_unix_s - 600 ? as_winter : as_summer;
  if (summer_ok) return as_summer;
  return as_winter;  // winter_ok, or the spring gap: one hour later
}

std::optional<int64_t> parse_sl_local_time(std::string_view text, int64_t near_unix_s) {
  size_t pos = 0;
  const auto p = read_iso(text, pos);
  if (!p || pos != text.size()) return std::nullopt;
  return from_stockholm(p->date, p->minute_of_day, p->second, near_unix_s);
}

std::optional<int64_t> parse_utc_time(std::string_view text) {
  size_t pos = 0;
  const auto p = read_iso(text, pos);
  if (!p || !read_char(text, pos, 'Z') || pos != text.size()) return std::nullopt;
  return to_utc_unix(*p);
}

std::optional<int64_t> parse_http_date(std::string_view text) {
  static constexpr std::array<std::string_view, 7> kDays{"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
  static constexpr std::array<std::string_view, 12> kMonths{"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  size_t pos = 0;
  if (text.size() < 3) return std::nullopt;
  bool is_day_name = false;
  for (const auto name : kDays) is_day_name = is_day_name || text.substr(0, 3) == name;
  if (!is_day_name) return std::nullopt;
  pos = 3;
  if (!read_char(text, pos, ',') || !read_char(text, pos, ' ')) return std::nullopt;
  const auto day = read_number(text, pos, 2);
  if (!day || !read_char(text, pos, ' ')) return std::nullopt;
  if (pos + 3 > text.size()) return std::nullopt;
  int32_t month = 0;
  for (size_t i = 0; i < kMonths.size(); ++i) {
    if (text.substr(pos, 3) == kMonths[i]) month = static_cast<int32_t>(i) + 1;
  }
  if (month == 0) return std::nullopt;
  pos += 3;
  if (!read_char(text, pos, ' ')) return std::nullopt;
  const auto year = read_number(text, pos, 4);
  if (!year || *year > 2099 || !read_char(text, pos, ' ')) return std::nullopt;  // a later year is a broken header
  const auto hour = read_number(text, pos, 2);
  if (!hour || !read_char(text, pos, ':')) return std::nullopt;
  const auto minute = read_number(text, pos, 2);
  if (!minute || !read_char(text, pos, ':')) return std::nullopt;
  const auto second = read_number(text, pos, 2);
  if (!second) return std::nullopt;
  if (text.substr(pos) != " GMT") return std::nullopt;
  if (*hour > 23 || *minute > 59 || *second > 59) return std::nullopt;
  Parts p;
  p.date = {*year, month, *day};
  p.minute_of_day = *hour * 60 + *minute;
  p.second = *second;
  return to_utc_unix(p);
}

}  // namespace local_time
