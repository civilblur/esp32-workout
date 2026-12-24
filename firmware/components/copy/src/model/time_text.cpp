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
// Lower case, as Swedish writes a date inside a sentence ("t.o.m. fre 11 dec", the Paus row).
constexpr std::string_view kSvPauseWeekdays[7] = {"mån", "tis", "ons", "tor", "fre", "lör", "sön"};
constexpr std::string_view kSvPauseMonths[12] = {"jan", "feb", "mar", "apr", "maj", "jun",
                                                 "jul", "aug", "sep", "okt", "nov", "dec"};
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
constexpr std::string_view kChineseDigits[11] = {"", "一", "二", "三", "四", "五", "六", "七", "八", "九", "十"};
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

CountdownParts to_countdown_parts(int32_t minutes, Language language) {
  constexpr int32_t kDayMin = 24 * 60;
  const auto part = [language](CopyId id, int32_t value) {
    const std::string number = std::to_string(value);
    const std::array<std::string_view, 1> values{number};
    return format_copy(id, language, values);
  };
  // A zero part is left out (owner 2026-12-09: "1d 0h doesn't make sense"): "1d", "2h".
  const auto small = [&part](CopyId id, int32_t value) { return value == 0 ? std::string() : part(id, value); };
  if (minutes >= kDayMin) {
    return {part(CopyId::duration_days_part, minutes / kDayMin), small(CopyId::duration_hours_part, minutes % kDayMin / 60)};
  }
  const int32_t whole = std::max<int32_t>(minutes, 0);
  return {part(CopyId::duration_hours_part, whole / 60), small(CopyId::duration_minutes_part, whole % 60)};
}

std::string to_countdown_text(int32_t minutes, Language language) {
  if (minutes < 0) return "\u2212" + std::to_string(-static_cast<int64_t>(minutes));
  if (!is_long_countdown(minutes)) return std::to_string(minutes);
  const CountdownParts parts = to_countdown_parts(minutes, language);
  return parts.small.empty() ? parts.large : parts.large + " " + parts.small;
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

std::string to_pause_date_text(int32_t month, int32_t day, int32_t weekday_mon0, Language language) {
  if (language != Language::sv) return to_short_date_text(month, day, weekday_mon0, language);
  const auto weekday = static_cast<std::size_t>(std::clamp<int32_t>(weekday_mon0, 0, 6));
  const auto month_index = static_cast<std::size_t>(std::clamp<int32_t>(month, 1, 12) - 1);
  return std::string(kSvPauseWeekdays[weekday]) + " " + std::to_string(day) + " " + std::string(kSvPauseMonths[month_index]);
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

std::string to_lunar_month_text(int32_t lunar_month, bool is_leap) {
  const auto month = static_cast<std::size_t>(std::clamp<int32_t>(lunar_month, 1, 12));
  std::string out = is_leap ? "閏" : "";
  if (month == 1) {
    out += "正";
  } else if (month <= 10) {
    out += kChineseDigits[month];
  } else {
    out += std::string(kChineseDigits[10]) + std::string(kChineseDigits[month - 10]);
  }
  return out + "月";
}

std::string to_lunar_day_text(int32_t lunar_day) {
  const auto day = static_cast<std::size_t>(std::clamp<int32_t>(lunar_day, 1, 30));
  if (day <= 10) return std::string("初") + std::string(kChineseDigits[day]);
  if (day < 20) return std::string(kChineseDigits[10]) + std::string(kChineseDigits[day - 10]);
  if (day == 20) return "二十";
  if (day < 30) return std::string("廿") + std::string(kChineseDigits[day - 20]);
  return "三十";
}

std::string to_lunar_date_text(int32_t lunar_month, int32_t lunar_day, bool is_leap) {
  return to_lunar_month_text(lunar_month, is_leap) + to_lunar_day_text(lunar_day);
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
