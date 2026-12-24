#include "copy/time_text.h"

#include "doctest/doctest.h"

using namespace copy;

TEST_CASE("clock text is 24-hour") {
  CHECK(to_clock_text(7 * 60 + 5) == "07:05");
  CHECK(to_clock_text(23 * 60 + 59) == "23:59");
  CHECK(to_clock_text(0) == "00:00");
}
TEST_CASE("date text per language") {
  CHECK(to_date_text(2026, 12, 2, 2, Language::sv) == "onsdag 2 december");
  CHECK(to_date_text(2026, 12, 2, 2, Language::zh_hk) == "12月2日 星期三");
  CHECK(to_date_text(2026, 5, 3, 6, Language::sv) == "söndag 3 maj");
  CHECK(to_date_text(2026, 5, 3, 6, Language::zh_hk) == "5月3日 星期日");
}
TEST_CASE("out-of-range inputs are clamped") {
  CHECK(to_clock_text(-5) == "00:00");
  CHECK(to_clock_text(5000) == "23:59");
  CHECK(to_date_text(2026, 13, 2, 9, Language::sv) == "söndag 2 december");
}
TEST_CASE("lunar date text as Hong Kong calendars write it") {
  CHECK(to_lunar_date_text(10, 24, false) == "十月廿四");
  CHECK(to_lunar_date_text(1, 1, false) == "正月初一");
  CHECK(to_lunar_date_text(8, 15, false) == "八月十五");
  CHECK(to_lunar_date_text(11, 20, false) == "十一月二十");
  CHECK(to_lunar_date_text(12, 30, false) == "十二月三十");
  CHECK(to_lunar_date_text(4, 10, true) == "閏四月初十");
}
TEST_CASE("lunar date text clamps out-of-range inputs") {
  CHECK(to_lunar_date_text(0, 0, false) == "正月初一");
  CHECK(to_lunar_date_text(13, 31, false) == "十二月三十");
}
TEST_CASE("weekday text per language, the date's numbers left out") {
  CHECK(to_weekday_text(2, Language::sv) == "onsdag");
  CHECK(to_weekday_text(2, Language::zh_hk) == "星期三");
  CHECK(to_weekday_text(9, Language::sv) == "söndag");
}
TEST_CASE("the birthday wheels' and list's texts") {
  CHECK(to_lunar_month_text(1, false) == "正月");
  CHECK(to_lunar_month_text(6, true) == "閏六月");
  CHECK(to_lunar_month_text(12, false) == "十二月");
  CHECK(to_lunar_day_text(1) == "初一");
  CHECK(to_lunar_day_text(16) == "十六");
  CHECK(to_lunar_day_text(29) == "廿九");
  CHECK(to_month_text(9, Language::sv) == "september");
  CHECK(to_month_text(9, Language::zh_hk) == "9月");
  CHECK(to_day_month_text(9, 26, Language::sv) == "26 september");
  CHECK(to_day_month_text(9, 26, Language::zh_hk) == "9月26日");
  CHECK(to_day_number_text(5, Language::zh_hk) == "5日");
  CHECK(to_year_text(1990, Language::zh_hk) == "1990年");
  CHECK(to_year_text(1990, Language::sv) == "1990");
}

TEST_CASE("short dates where space is tight: the status bar, the pause line") {
  CHECK(to_short_date_text(12, 11, 4, Language::sv) == "Fre, 11 Dec");
  CHECK(to_short_date_text(12, 2, 2, Language::sv) == "Ons, 2 Dec");
  CHECK(to_pause_date_text(12, 10, 3, Language::sv) == "tor 10 dec");
  CHECK(to_pause_date_text(12, 11, 4, Language::zh_hk) == "12月11日 週五");
  CHECK(to_status_date_text(2026, 12, 7, 0, Language::sv) == "Mån, 7 Dec");
  CHECK(to_short_date_text(5, 14, 3, Language::sv) == "Tor, 14 Maj");
  CHECK(to_short_date_text(9, 30, 2, Language::sv) == "Ons, 30 Sep");
  CHECK(to_short_date_text(12, 2, 2, Language::zh_hk) == "12月2日 週三");
  CHECK(to_short_date_text(12, 11, 6, Language::zh_hk) == "12月11日 週日");
  CHECK(to_short_date_text(13, 40, 9, Language::sv) == "Sön, 40 Dec");  // clamped month and weekday
}


// A12 (owner 2026-12-09): minutes under an hour, "2h 15min" to a day, "4d 7h" from a day, nothing smaller, rounded down.
TEST_CASE("countdown text: minutes, hours and minutes, days and hours") {
  using copy::Language;
  CHECK(copy::to_countdown_text(0, Language::sv) == "0");
  CHECK(copy::to_countdown_text(59, Language::sv) == "59");
  CHECK(copy::to_countdown_text(60, Language::sv) == "1h");  // a zero part is left out (owner 2026-12-09)
  CHECK(copy::to_countdown_text(135, Language::sv) == "2h 15min");
  CHECK(copy::to_countdown_text(24 * 60 - 1, Language::sv) == "23h 59min");
  CHECK(copy::to_countdown_text(24 * 60, Language::sv) == "1d");
  CHECK(copy::to_countdown_text(4 * 24 * 60 + 7 * 60 + 59, Language::sv) == "4d 7h");  // nothing smaller
  CHECK(copy::to_countdown_text(135, Language::zh_hk) == "2 小時 15 分鐘");  // spaced as "7 分鐘" (UX review)
  CHECK(copy::to_countdown_text(4 * 24 * 60 + 7 * 60, Language::zh_hk) == "4 日 7 小時");
  const copy::CountdownParts hours = copy::to_countdown_parts(75, Language::sv);
  CHECK(hours.large == "1h");
  CHECK(hours.small == "15min");
  const copy::CountdownParts days = copy::to_countdown_parts(4 * 24 * 60 + 7 * 60 + 30, Language::zh_hk);
  CHECK(days.large == "4 日");
  CHECK(days.small == "7 小時");
  CHECK(copy::to_short_weekday_text(5, Language::sv) == "Lör");
  CHECK(copy::to_short_weekday_text(5, Language::zh_hk) == "週六");
  CHECK(copy::to_countdown_text(-3, Language::sv) == "−3");  // past: never long, the minus sign
  CHECK(copy::is_long_countdown(60));
  CHECK_FALSE(copy::is_long_countdown(59));
}

// A12 (owner 2026-12-09: "1d 0h doesn't make sense"): a zero part is left out; flooring stays.
TEST_CASE("long countdowns: no zero part") {
  using copy::Language;
  CHECK(copy::to_countdown_text(59, Language::sv) == "59");
  CHECK(copy::to_countdown_text(60, Language::sv) == "1h");
  CHECK(copy::to_countdown_text(61, Language::sv) == "1h 1min");
  CHECK(copy::to_countdown_text(2 * 60, Language::sv) == "2h");
  CHECK(copy::to_countdown_text(2 * 60 + 59, Language::sv) == "2h 59min");
  CHECK(copy::to_countdown_text(24 * 60 - 1, Language::sv) == "23h 59min");
  CHECK(copy::to_countdown_text(24 * 60, Language::sv) == "1d");
  CHECK(copy::to_countdown_text(24 * 60 + 59, Language::sv) == "1d");  // the minutes are below a day's parts
  CHECK(copy::to_countdown_text(25 * 60, Language::sv) == "1d 1h");
  CHECK(copy::to_countdown_text(2 * 24 * 60 + 30, Language::sv) == "2d");
  CHECK(copy::to_countdown_text(2 * 60, Language::zh_hk) == "2 小時");
  CHECK(copy::to_countdown_text(24 * 60, Language::zh_hk) == "1 日");
  CHECK(copy::to_countdown_text(25 * 60, Language::zh_hk) == "1 日 1 小時");
  const copy::CountdownParts day = copy::to_countdown_parts(24 * 60 + 10, Language::sv);
  CHECK(day.large == "1d");
  CHECK(day.small.empty());
  const copy::CountdownParts hours = copy::to_countdown_parts(2 * 60, Language::zh_hk);
  CHECK(hours.large == "2 小時");
  CHECK(hours.small.empty());
}

TEST_CASE("English dates, American (owner 2026-12-15): the weekday, a comma, the month first") {
  CHECK(to_date_text(2026, 12, 2, 2, Language::en) == "Wednesday, December 2");
  CHECK(to_short_date_text(12, 2, 2, Language::en) == "Wed, Dec 2");
  CHECK(to_status_date_text(2026, 12, 7, 0, Language::en) == "Mon, Dec 7");
  CHECK(to_pause_date_text(12, 11, 4, Language::en) == "Fri, Dec 11");
  CHECK(to_short_weekday_text(5, Language::en) == "Sat");
  CHECK(to_weekday_text(2, Language::en) == "Wednesday");
  CHECK(to_month_text(9, Language::en) == "September");
  CHECK(to_day_month_text(9, 26, Language::en) == "September 26");
  CHECK(to_day_number_text(26, Language::en) == "26");
  CHECK(to_year_text(1990, Language::en) == "1990");
}

TEST_CASE("English long countdowns: \"1h 14min\", \"1d 21h\"") {
  CHECK(to_countdown_text(74, Language::en) == "1h 14min");
  CHECK(to_countdown_text(24 * 60 + 21 * 60, Language::en) == "1d 21h");
  CHECK(to_countdown_text(13, Language::en) == "13");
}
