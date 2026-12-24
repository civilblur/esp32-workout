#pragma once
#include <cstdint>
#include <string>

#include "copy/language.h"

namespace copy {

// "07:42", 24-hour in every language (A17). Clamp policy (no asserts): minute_of_day is clamped to 0..1439.
std::string to_clock_text(int32_t minute_of_day);

// A countdown: minutes and two-digit seconds, "0:52", "1:30", "10:00". Below 0 is 0.
std::string to_duration_text(int32_t seconds);

// How long ago, in English: "Today", "Yesterday", "3 days ago", from 14 days whole weeks ("2 weeks ago"). Below 0 (a
// clock behind) is today.
std::string to_days_ago_text(int32_t days);

// The short weekday, as the status bar's date writes it: "Lör", "週六". weekday_mon0 is clamped to 0..6.
std::string to_short_weekday_text(int32_t weekday_mon0, Language language);

// weekday_mon0: 0 = Monday ... 6 = Sunday. Clamp policy (no asserts): weekday_mon0 is clamped to 0..6, month to 1..12;
// day is printed as given. year is unused. Swedish: "onsdag 2 december"; English:
// "Wednesday, December 2"; Chinese: "12月2日 星期三".
std::string to_date_text(int32_t year, int32_t month, int32_t day, int32_t weekday_mon0, Language language);

// The short date where space is tight (owner 2026-12-03; capitalised owner 2026-12-07): "Fre, 11 Dec", "Fri, Dec 11",
// "12月11日 週五".
// Clamp policy as to_date_text.
std::string to_short_date_text(int32_t month, int32_t day, int32_t weekday_mon0, Language language);

// The date at the top left of every tab (A18, owner 2026-12-07): Swedish "Mån, 7 Dec" (the short form, a capital month),
// English "Mon, Dec 7",
// Chinese as to_date_text ("12月7日 星期一").
std::string to_status_date_text(int32_t year, int32_t month, int32_t day, int32_t weekday_mon0, Language language);

// The weekday alone, as to_date_text writes it: "onsdag", "星期三". For the secondary language under a date shown in
// the primary one, so the date's numbers show once (REQUIREMENTS I6). weekday_mon0 is clamped to 0..6.
std::string to_weekday_text(int32_t weekday_mon0, Language language);

// A Gregorian month alone, as to_date_text writes it: "september", "9月" (the birthday wheels). month clamped to 1..12.
std::string to_month_text(int32_t month, Language language);

// The day and month without the weekday, as to_date_text writes them: "26 september", "9月26日" (a birthday's next
// date in the birthdays list). month clamped to 1..12.
std::string to_day_month_text(int32_t month, int32_t day, Language language);

// A Chinese wheel's day and year: "26日", "1990年". Swedish: the number alone.
std::string to_day_number_text(int32_t day, Language language);
std::string to_year_text(int32_t year, Language language);

}  // namespace copy
