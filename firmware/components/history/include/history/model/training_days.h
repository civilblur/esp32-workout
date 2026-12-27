#pragma once
// GLOSSARY "Training day": what the heat map, the weekly target and the reminder count.
#include <cstdint>
#include <vector>

#include "calendar/date.h"
#include "history/model/training_state.h"

namespace history {

// The day numbers (calendar::to_day_number) of the counted sessions that have a counted set; sorted, each once.
std::vector<int32_t> get_training_days(const TrainingState& state);

// The day number of the Monday of the date's week.
int32_t get_week_start(const calendar::Date& date);

// The training days (get_training_days) from the Monday of today's week to today: HOME's THIS WEEK.
int32_t count_this_week(const std::vector<int32_t>& days, const calendar::Date& today);

// Calendar days from the day number to today, as HOME says "days ago". 0 for a day after today (a clock set back).
int32_t count_days_since(int32_t day_number, const calendar::Date& today);

}  // namespace history
