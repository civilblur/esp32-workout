#include "reminder/model/reminder.h"

#include <charconv>
#include <cstdio>

#include "history/model/training_days.h"

namespace reminder {
namespace {

std::optional<int32_t> parse_number(std::string_view text) {
  int32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

}  // namespace

ReminderView get_reminder(std::optional<calendar::Date> last_training_day, calendar::Date today,
                          const history::TrainingSettings& settings) {
  if (!last_training_day) return {};
  const int32_t days = history::count_days_since(calendar::to_day_number(*last_training_day), today);
  ReminderView view{.days_since = days, .days_left = settings.remind_after_days - days};

  const int32_t heads_up_day = settings.remind_after_days - settings.heads_up_days;
  if (days >= settings.remind_after_days) {
    view.notice = Notice::reminder;
  } else if (days == heads_up_day && heads_up_day >= 1) {  // so never on a day you trained
    view.notice = Notice::heads_up;
  }
  return view;
}

std::string format_day(const calendar::Date& day) {
  char text[16];
  // int casts: int32_t is long on the device (xtensa), and %d wants int.
  std::snprintf(text, sizeof text, "%04d-%02d-%02d", static_cast<int>(day.year), static_cast<int>(day.month),
                static_cast<int>(day.day));
  return text;
}

std::optional<calendar::Date> parse_day(std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return std::nullopt;
  const auto year = parse_number(text.substr(0, 4));
  const auto month = parse_number(text.substr(5, 2));
  const auto day = parse_number(text.substr(8, 2));
  if (!year || !month || !day) return std::nullopt;
  const calendar::Date date{*year, *month, *day};
  if (!calendar::is_valid(date)) return std::nullopt;
  return date;
}

}  // namespace reminder
