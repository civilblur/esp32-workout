#include "history/model/training_days.h"

#include <algorithm>

#include "session/model/session_rules.h"

namespace history {

std::vector<int32_t> get_training_days(const TrainingState& state) {
  std::vector<journal::RecordId> with_sets;  // sessions with a visible set of an exercise on record
  for (const session::LoggedSet& set : state.sets) {
    if (!set.is_hidden && state.find_exercise(set.exercise_id) != nullptr) with_sets.push_back(set.session_id);
  }
  std::ranges::sort(with_sets);

  std::vector<int32_t> days;
  for (const session::Session* session : find_counted_sessions(state)) {
    // Such a set of a counted session is a counted set.
    if (std::ranges::binary_search(with_sets, session->id)) {
      days.push_back(calendar::to_day_number(session::get_session_day(*session)));
    }
  }
  std::ranges::sort(days);
  const auto repeats = std::ranges::unique(days);
  days.erase(repeats.begin(), repeats.end());
  return days;
}

int32_t get_week_start(const calendar::Date& date) {
  return calendar::to_day_number(date) - calendar::get_weekday_mon0(date);
}

int32_t count_this_week(const std::vector<int32_t>& days, const calendar::Date& today) {
  const int32_t today_number = calendar::to_day_number(today);
  const int32_t monday = get_week_start(today);
  return static_cast<int32_t>(
      std::ranges::count_if(days, [&](int32_t day) { return day >= monday && day <= today_number; }));
}

int32_t count_days_since(int32_t day_number, const calendar::Date& today) {
  return std::max<int32_t>(0, calendar::to_day_number(today) - day_number);
}

}  // namespace history
