#include "calendar/date.h"

namespace calendar {

bool is_leap_year(int32_t year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int32_t get_days_in_month(int32_t year, int32_t month) {
  constexpr int32_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  return month == 2 && is_leap_year(year) ? 29 : kDays[month - 1];
}

bool is_valid(const Date& date) { return date.day >= 1 && date.day <= get_days_in_month(date.year, date.month); }

// Howard Hinnant's days_from_civil and civil_from_days (public domain, howardhinnant.github.io/date_algorithms.html).
int32_t to_day_number(const Date& date) {
  constexpr int32_t kMaxYear = 5000000;
  const int32_t clamped_year = date.year > kMaxYear ? kMaxYear : (date.year < -kMaxYear ? -kMaxYear : date.year);
  const int32_t year = date.month <= 2 ? clamped_year - 1 : clamped_year;
  const int32_t era = (year >= 0 ? year : year - 399) / 400;
  const int32_t year_of_era = year - era * 400;
  const int32_t day_of_year = (153 * (date.month + (date.month > 2 ? -3 : 9)) + 2) / 5 + date.day - 1;
  const int32_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return era * 146097 + day_of_era - 719468;
}

Date from_day_number(int32_t day_number) {
  const int32_t shifted = day_number + 719468;
  const int32_t era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
  const int32_t day_of_era = shifted - era * 146097;
  const int32_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
  const int32_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
  const int32_t month_index = (5 * day_of_year + 2) / 153;
  const int32_t day = day_of_year - (153 * month_index + 2) / 5 + 1;
  const int32_t month = month_index < 10 ? month_index + 3 : month_index - 9;
  return {year_of_era + era * 400 + (month <= 2 ? 1 : 0), month, day};
}

int32_t get_weekday_mon0(const Date& date) {
  const int32_t days = to_day_number(date);  // 1970-01-01 was a Thursday (3)
  return ((days % 7) + 7 + 3) % 7;
}

}  // namespace calendar
