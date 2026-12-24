#include "history/model/heat_map.h"

#include <doctest/doctest.h>

#include <vector>

#include "history_test_support.h"

using history::DayMark;
using history::HeatWeek;
using test_support::kToday;

namespace {

int32_t day(int32_t month, int32_t month_day) { return calendar::to_day_number({2026, month, month_day}); }

std::vector<HeatWeek> flatten(const std::vector<history::HeatMonth>& months) {
  std::vector<HeatWeek> weeks;
  for (const auto& month : months) weeks.insert(weeks.end(), month.weeks.begin(), month.weeks.end());
  return weeks;
}

}  // namespace

TEST_CASE("heat_map.sixteen_weeks_grouped_by_the_mondays_month") {
  const auto months = history::make_heat_map({}, kToday, 2);
  REQUIRE(months.size() == 4);
  CHECK(months[0].month == 9);
  CHECK(months[1].month == 10);
  CHECK(months[2].month == 11);
  CHECK(months[3].month == 12);
  CHECK(months[0].weeks.size() == 4);
  CHECK(months[1].weeks.size() == 4);
  CHECK(months[2].weeks.size() == 5);  // the week of Monday 30 November is November
  CHECK(months[3].weeks.size() == 3);
  const auto weeks = flatten(months);
  REQUIRE(weeks.size() == 16);
  CHECK(weeks.front().monday == calendar::Date{2026, 9, 7});
  CHECK(weeks.back().monday == calendar::Date{2026, 12, 21});
  CHECK(months[2].weeks.back().monday == calendar::Date{2026, 11, 30});
}

TEST_CASE("heat_map.day_marks") {
  const std::vector<int32_t> days{day(12, 15), day(12, 21), day(12, 24), day(12, 25)};
  const auto weeks = flatten(history::make_heat_map(days, kToday, 2));
  const auto& current = weeks.back();
  CHECK(current.days[0] == DayMark::trained_this_week);
  CHECK(current.days[1] == DayMark::empty);
  CHECK(current.days[3] == DayMark::trained_this_week);  // today
  CHECK(current.days[4] == DayMark::future);             // also when a set is stamped there
  CHECK(current.days[5] == DayMark::future);
  CHECK(current.days[6] == DayMark::future);
  const auto& last = weeks[weeks.size() - 2];
  CHECK(last.days[1] == DayMark::trained);
  CHECK(last.days[6] == DayMark::empty);
}

TEST_CASE("heat_map.fulfilled_at_the_target") {
  const std::vector<int32_t> days{day(12, 8), day(12, 15), day(12, 17), day(12, 21), day(12, 22)};
  auto weeks = flatten(history::make_heat_map(days, kToday, 2));
  CHECK(weeks.back().is_fulfilled);  // the current week, once reached
  CHECK(weeks[14].is_fulfilled);
  CHECK_FALSE(weeks[13].is_fulfilled);
  weeks = flatten(history::make_heat_map(days, kToday, 3));
  CHECK_FALSE(weeks.back().is_fulfilled);
  CHECK_FALSE(weeks[14].is_fulfilled);
}

TEST_CASE("heat_map.week_count") {
  const auto months = history::make_heat_map({}, kToday, 2, 1);
  REQUIRE(months.size() == 1);
  CHECK(months[0].month == 12);
  CHECK(months[0].weeks.size() == 1);
}
