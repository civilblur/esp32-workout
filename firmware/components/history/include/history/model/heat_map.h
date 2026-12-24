#pragma once
// GLOSSARY "Heat map": one mark per day, in week columns grouped by month.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "calendar/date.h"

namespace history {

enum class DayMark : uint8_t { empty, trained, trained_this_week, future };

struct HeatWeek {
  calendar::Date monday;
  std::array<DayMark, 7> days{};  // Monday first
  bool is_fulfilled = false;      // GLOSSARY "Fulfilled week"
};

struct HeatMonth {
  int32_t month = 1;  // 1..12, of its weeks' Mondays
  std::vector<HeatWeek> weeks{};
};

// The last week_count weeks, ending with today's. training_days: day numbers, sorted (get_training_days).
std::vector<HeatMonth> make_heat_map(std::span<const int32_t> training_days, calendar::Date today,
                                     int32_t weekly_target, int32_t week_count = 16);

}  // namespace history
