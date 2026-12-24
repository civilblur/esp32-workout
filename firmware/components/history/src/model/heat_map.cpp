#include "history/model/heat_map.h"

#include <algorithm>

#include "history/model/training_days.h"

namespace history {

std::vector<HeatMonth> make_heat_map(std::span<const int32_t> training_days, calendar::Date today,
                                     int32_t weekly_target, int32_t week_count) {
  const int32_t today_number = calendar::to_day_number(today);
  const int32_t this_monday = get_week_start(today);

  std::vector<HeatMonth> months;
  for (int32_t monday = this_monday - 7 * (week_count - 1); monday <= this_monday; monday += 7) {
    HeatWeek week{.monday = calendar::from_day_number(monday)};
    const DayMark trained = monday == this_monday ? DayMark::trained_this_week : DayMark::trained;
    int32_t trained_count = 0;
    for (int32_t i = 0; i < 7; ++i) {
      DayMark& mark = week.days[static_cast<size_t>(i)];
      if (monday + i > today_number) {
        mark = DayMark::future;
      } else if (std::ranges::binary_search(training_days, monday + i)) {
        mark = trained;
        ++trained_count;
      }
    }
    week.is_fulfilled = trained_count >= weekly_target;
    if (months.empty() || months.back().month != week.monday.month) months.push_back({.month = week.monday.month});
    months.back().weeks.push_back(week);
  }
  return months;
}

}  // namespace history
