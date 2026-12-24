#pragma once
// A Gregorian date and the day arithmetic the lunar calendar and birthdays need. Pure functions, no clock.
#include <compare>
#include <cstdint>

namespace calendar {

struct Date {
  int32_t year = 1970;
  int32_t month = 1;  // 1..12
  int32_t day = 1;    // 1..31
  auto operator<=>(const Date&) const = default;
};

bool is_leap_year(int32_t year);

// 28..31; 0 for a month outside 1..12.
int32_t get_days_in_month(int32_t year, int32_t month);

// Whether the date exists (month 1..12, day 1..its month's days).
bool is_valid(const Date& date);

// Days since 1970-01-01 (negative before it), for a valid date; and back. A year beyond +-5,000,000 is clamped to it,
// so the arithmetic never overflows.
int32_t to_day_number(const Date& date);
Date from_day_number(int32_t day_number);

// 0 = Monday ... 6 = Sunday (as copy::to_date_text wants it).
int32_t get_weekday_mon0(const Date& date);

}  // namespace calendar
