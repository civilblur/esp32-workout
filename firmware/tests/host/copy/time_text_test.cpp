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


TEST_CASE("short weekday text") {
  CHECK(copy::to_short_weekday_text(5, copy::Language::sv) == "Lör");
  CHECK(copy::to_short_weekday_text(5, copy::Language::zh_hk) == "週六");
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
