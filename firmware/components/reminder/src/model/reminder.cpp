#include "reminder/model/reminder.h"

#include "history/model/training_days.h"

namespace reminder {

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

}  // namespace reminder
