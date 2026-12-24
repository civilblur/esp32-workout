#include "copy/time_text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "copy/copy.h"

namespace copy {

namespace {
constexpr std::string_view kSvWeekdays[7] = {"måndag", "tisdag", "onsdag", "torsdag", "fredag", "lördag", "söndag"};
constexpr std::string_view kSvMonths[12] = {"januari", "februari", "mars",      "april",   "maj",      "juni",
                                            "juli",    "augusti",  "september", "oktober", "november", "december"};
// Capitalised (owner 2026-12-07): "Mån, 7 Dec". Not Swedish style, but it reads better.
constexpr std::string_view kSvShortWeekdays[7] = {"Mån", "Tis", "Ons", "Tor", "Fre", "Lör", "Sön"};
constexpr std::string_view kSvShortMonths[12] = {"Jan", "Feb", "Mar", "Apr", "Maj", "Jun",
                                                 "Jul", "Aug", "Sep", "Okt", "Nov", "Dec"};
// English, American (owner 2026-12-15): "Wednesday, December 2", "Wed, Dec 2": the weekday, a comma, the month first.
constexpr std::string_view kEnWeekdays[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
constexpr std::string_view kEnMonths[12] = {"January", "February", "March",     "April",   "May",      "June",
                                            "July",    "August",   "September", "October", "November", "December"};
constexpr std::string_view kEnShortWeekdays[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
constexpr std::string_view kEnShortMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
constexpr std::string_view kZhShortWeekdays[7] = {"週一", "週二", "週三", "週四", "週五", "週六", "週日"};
constexpr std::string_view kZhWeekdays[7] = {"星期一", "星期二", "星期三", "星期四", "星期五", "星期六", "星期日"};

std::string two_digits(int32_t value) {
  std::string out;
  out += static_cast<char>('0' + (value / 10) % 10);
  out += static_cast<char>('0' + value % 10);
  return out;
}
}  // namespace

std::string to_clock_text(int32_t minute_of_day) {
  const int32_t minute = std::clamp<int32_t>(minute_of_day, 0, 1439);
  return two_digits(minute / 60) + ":" + two_digits(minute % 60);
}

std::string to_duration_text(int32_t seconds) {
  const int32_t whole = std::max<int32_t>(seconds, 0);
  return std::to_string(whole / 60) + ":" + two_digits(whole % 60);
}

std::string to_days_ago_text(int32_t days) {
  if (days <= 0) return std::string(get_copy(CopyId::today, Language::en));
  if (days == 1) return std::string(get_copy(CopyId::yesterday, Language::en));
  const bool is_weeks = days >= 14;
  const std::string count = std::to_string(is_weeks ? days / 7 : days);
  const std::string_view values[] = {count};
  return format_copy(is_weeks ? CopyId::weeks_ago : CopyId::days_ago, Language::en, values);
}

std::string to_short_weekday_text(int32_t weekday_mon0, Language language) {
  const auto weekday = static_cast<size_t>(std::clamp<int32_t>(weekday_mon0, 0, 6));
  if (language == Language::en) return std::string(kEnShortWeekdays[weekday]);
  return std::string(language == Language::sv ? kSvShortWeekdays[weekday] : kZhShortWeekdays[weekday]);
}

std::string to_date_text(int32_t year, int32_t month, int32_t day, int32_t weekday_mon0, Language language) {
  (void)year;
  const auto weekday = static_cast<std::size_t>(std::clamp<int32_t>(weekday_mon0, 0, 6));
  const auto month_index = static_cast<std::size_t>(std::clamp<int32_t>(month, 1, 12) - 1);
  if (language == Language::sv) {
    return std::string(kSvWeekdays[weekday]) + " " + std::to_string(day) + " " + std::string(kSvMonths[month_index]);
  }
  if (language == Language::en) {
    return std::string(kEnWeekdays[weekday]) + ", " + std::string(kEnMonths[month_index]) + " " + std::to_string(day);
  }
  return std::to_string(month_index + 1) + "月" + std::to_string(day) + "日 " + std::string(kZhWeekdays[weekday]);
}

std::string to_short_date_text(int32_t month, int32_t day, int32_t weekday_mon0, Language language) {
  const auto weekday = static_cast<std::size_t>(std::clamp<int32_t>(weekday_mon0, 0, 6));
  const auto month_index = static_cast<std::size_t>(std::clamp<int32_t>(month, 1, 12) - 1);
  if (language == Language::sv) {
    return std::string(kSvShortWeekdays[weekday]) + ", " + std::to_string(day) + " " +
           std::string(kSvShortMonths[month_index]);
  }
  if (language == Language::en) {
    return std::string(kEnShortWeekdays[weekday]) + ", " + std::string(kEnShortMonths[month_index]) + " " +
           std::to_string(day);
  }
  return std::to_string(month_index + 1) + "月" + std::to_string(day) + "日 " + std::string(kZhShortWeekdays[weekday]);
}

std::string to_status_date_text(int32_t year, int32_t month, int32_t day, int32_t weekday_mon0, Language language) {
  if (copy::is_latin(language)) return to_short_date_text(month, day, weekday_mon0, language);
  return to_date_text(year, month, day, weekday_mon0, language);
}

std::string to_weekday_text(int32_t weekday_mon0, Language language) {
  const auto weekday = static_cast<std::size_t>(std::clamp<int32_t>(weekday_mon0, 0, 6));
  if (language == Language::en) return std::string(kEnWeekdays[weekday]);
  return std::string(language == Language::sv ? kSvWeekdays[weekday] : kZhWeekdays[weekday]);
}

std::string to_month_text(int32_t month, Language language) {
  const auto month_index = static_cast<std::size_t>(std::clamp<int32_t>(month, 1, 12) - 1);
  if (language == Language::sv) return std::string(kSvMonths[month_index]);
  if (language == Language::en) return std::string(kEnMonths[month_index]);
  return std::to_string(month_index + 1) + "月";
}

std::string to_day_month_text(int32_t month, int32_t day, Language language) {
  if (language == Language::en) return to_month_text(month, language) + " " + std::to_string(day);
  if (copy::is_latin(language)) return std::to_string(day) + " " + to_month_text(month, language);
  return to_month_text(month, language) + std::to_string(day) + "日";
}

std::string to_day_number_text(int32_t day, Language language) {
  return copy::is_latin(language) ? std::to_string(day) : std::to_string(day) + "日";
}

std::string to_year_text(int32_t year, Language language) {
  return copy::is_latin(language) ? std::to_string(year) : std::to_string(year) + "年";
}

}  // namespace copy
