#include "reminder/model/reminder.h"

#include <doctest/doctest.h>

#include "history/model/home_summary.h"
#include "history_test_support.h"

using reminder::get_reminder;
using reminder::Notice;

namespace {

constexpr calendar::Date kToday{2027, 1, 1};

calendar::Date days_ago(int32_t days) { return calendar::from_day_number(calendar::to_day_number(kToday) - days); }

history::TrainingSettings make_settings(int32_t remind_after_days, int32_t heads_up_days) {
  return {.remind_after_days = remind_after_days, .heads_up_days = heads_up_days};
}

}  // namespace

TEST_CASE("reminder.heads_up_then_reminder") {
  const auto settings = make_settings(3, 1);
  CHECK(get_reminder(days_ago(0), kToday, settings).notice == Notice::none);
  CHECK(get_reminder(days_ago(1), kToday, settings).notice == Notice::none);
  const auto heads_up = get_reminder(days_ago(2), kToday, settings);
  CHECK(heads_up.notice == Notice::heads_up);
  CHECK(heads_up.days_since == 2);
  CHECK(heads_up.days_left == 1);
  const auto due = get_reminder(days_ago(3), kToday, settings);
  CHECK(due.notice == Notice::reminder);
  CHECK(due.days_since == 3);
  CHECK(due.days_left == 0);
  CHECK(get_reminder(days_ago(9), kToday, settings).notice == Notice::reminder);
}

TEST_CASE("reminder.no_heads_up_without_a_day_for_it") {
  CHECK(get_reminder(days_ago(0), kToday, make_settings(1, 1)).notice == Notice::none);
  CHECK(get_reminder(days_ago(1), kToday, make_settings(1, 1)).notice == Notice::reminder);
  CHECK(get_reminder(days_ago(0), kToday, make_settings(3, 3)).notice == Notice::none);
  CHECK(get_reminder(days_ago(3), kToday, make_settings(3, 0)).notice == Notice::reminder);
}

TEST_CASE("reminder.a_clock_behind_the_last_day_reads_as_today") {
  const auto view = get_reminder(days_ago(-2), kToday, make_settings(3, 1));
  CHECK(view.notice == Notice::none);
  CHECK(view.days_since == 0);
  CHECK(view.days_left == 3);
}

TEST_CASE("reminder.no_history") {
  const auto view = get_reminder(std::nullopt, kToday, make_settings(3, 1));
  CHECK(view.notice == Notice::none);
  CHECK(view.days_since == 0);
  CHECK(view.days_left == 0);
}

// 00:30 in Stockholm is 23:30 the day before in UTC: the days count from HOME's today, the local one.
TEST_CASE("reminder.just_after_local_midnight") {
  auto state = test_support::make_seed_state();
  const auto at = test_support::make_december_ms(22, 18);
  test_support::add_set(state, test_support::add_session(state, at), state.exercises.front().id, at);
  const auto summary = history::make_home_summary(state, {test_support::make_december_ms(24, 0, 30), false});
  const auto view = get_reminder(calendar::Date{2026, 12, 22}, summary.today, make_settings(3, 1));
  CHECK(view.notice == Notice::heads_up);
  CHECK(view.days_since == summary.days_since_last);
  CHECK(view.days_since == 2);
}
