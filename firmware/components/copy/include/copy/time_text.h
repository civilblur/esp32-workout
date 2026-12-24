#pragma once
#include <cstdint>
#include <string>

#include "copy/language.h"

namespace copy {

// "07:42", 24-hour in every language (A17). Clamp policy (no asserts): minute_of_day is clamped to 0..1439.
std::string to_clock_text(int32_t minute_of_day);

// A leave countdown's minutes as the screen writes them (REQUIREMENTS A12, owner 2026-12-09): under 60 the number
// alone ("13": the unit is the value block's or the row's own words); from 60 hours and minutes ("2h 15min",
// "2 小時 15 分鐘"); from 24 h days and hours ("4d 7h", "4 日 7 小時"), nothing smaller; a zero part left out ("1d", "2h"). Whole units, rounded down. A
// negative count (past the leave time) is never long: the number alone, with U+2212.
std::string to_countdown_text(int32_t minutes, Language language);
// Whether to_countdown_text writes minutes in hours or days (no unit of its own to add).
inline bool is_long_countdown(int32_t minutes) { return minutes >= 60; }
// A long countdown's two parts, larger first: {"2h", "15min"}, {"4d", "7h"}, {"2 小時", "15 分鐘"}; a zero part is
// left out, small empty: {"1d", ""}, {"2h", ""} (owner 2026-12-09). to_countdown_text joins them with a space.
// minutes must be long (is_long_countdown).
struct CountdownParts {
  std::string large;
  std::string small;
};
CountdownParts to_countdown_parts(int32_t minutes, Language language);

// The short weekday, as the status bar's date writes it: "Lör", "週六". weekday_mon0 is clamped to 0..6.
std::string to_short_weekday_text(int32_t weekday_mon0, Language language);

// weekday_mon0: 0 = Monday ... 6 = Sunday. Clamp policy (no asserts): weekday_mon0 is clamped to 0..6, month to 1..12;
// day is printed as given. year is unused (kept for a future lunar date). Swedish: "onsdag 2 december"; English:
// "Wednesday, December 2"; Chinese: "12月2日 星期三".
std::string to_date_text(int32_t year, int32_t month, int32_t day, int32_t weekday_mon0, Language language);

// The short date where space is tight (owner 2026-12-03; capitalised owner 2026-12-07): "Fre, 11 Dec", "Fri, Dec 11",
// "12月11日 週五".
// Clamp policy as to_date_text.
std::string to_short_date_text(int32_t month, int32_t day, int32_t weekday_mon0, Language language);

// The date inside a sentence ("t.o.m. fre 11 dec", the Paus row, A18): lower case as Swedish writes it; English and
// Chinese as their short date ("Fri, Dec 11", "12月11日 週五").
std::string to_pause_date_text(int32_t month, int32_t day, int32_t weekday_mon0, Language language);

// The date at the top left of every tab (A18, owner 2026-12-07): Swedish "Mån, 7 Dec" (the short form, a capital month),
// English "Mon, Dec 7",
// Chinese as to_date_text ("12月7日 星期一").
std::string to_status_date_text(int32_t year, int32_t month, int32_t day, int32_t weekday_mon0, Language language);

// The weekday alone, as to_date_text writes it: "onsdag", "星期三". For the secondary language under a date shown in
// the primary one, so the date's numbers show once (REQUIREMENTS I6). weekday_mon0 is clamped to 0..6.
std::string to_weekday_text(int32_t weekday_mon0, Language language);

// The Chinese lunar date as Hong Kong calendars print it (REQUIREMENTS A19): "十月廿四", "正月初一", "閏四月初十".
// lunar_month 1..12 (1 is 正月), lunar_day 1..30, is_leap for a leap month (閏). Clamp policy (no asserts): month to
// 1..12, day to 1..30. Working out the lunar date from a solar date is not done here (it needs a table, J5/J8).
std::string to_lunar_date_text(int32_t lunar_month, int32_t lunar_day, bool is_leap);

// The two halves of to_lunar_date_text: "正月", "八月", "閏四月"; "初一", "十六", "三十".
// Clamp policy as to_lunar_date_text.
std::string to_lunar_month_text(int32_t lunar_month, bool is_leap);
std::string to_lunar_day_text(int32_t lunar_day);

// A Gregorian month alone, as to_date_text writes it: "september", "9月" (the birthday wheels). month clamped to 1..12.
std::string to_month_text(int32_t month, Language language);

// The day and month without the weekday, as to_date_text writes them: "26 september", "9月26日" (a birthday's next
// date in the birthdays list). month clamped to 1..12.
std::string to_day_month_text(int32_t month, int32_t day, Language language);

// A Chinese wheel's day and year: "26日", "1990年". Swedish: the number alone.
std::string to_day_number_text(int32_t day, Language language);
std::string to_year_text(int32_t year, Language language);

}  // namespace copy
