#pragma once
// GLOSSARY "Reminder" and "Heads-up" (design "Reminder").
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "calendar/date.h"
#include "history/model/training_settings.h"

namespace reminder {

enum class Notice { none, heads_up, reminder };

struct ReminderView {
  Notice notice = Notice::none;
  int32_t days_since = 0;  // since the last training day; never negative
  int32_t days_left = 0;   // until the reminder day; 0 or less once it is here
};

// All zero without a last training day.
ReminderView get_reminder(std::optional<calendar::Date> last_training_day, calendar::Date today,
                          const history::TrainingSettings& settings);

// "2026-12-24"; and back (none for anything else).
std::string format_day(const calendar::Date& day);
std::optional<calendar::Date> parse_day(std::string_view text);

}  // namespace reminder
