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

}  // namespace history
