// reminder/model/takeover.h: the reminder takeover's rule and its dismissal's text (GLOSSARY "Reminder takeover").
#include "reminder/model/takeover.h"

#include <doctest/doctest.h>

using reminder::Dismissal;
using reminder::get_takeover_notice;
using reminder::Notice;
using reminder::TakeoverInput;

namespace {

constexpr calendar::Date kDay{2026, 12, 28};
const int32_t kToday = calendar::to_day_number(kDay);

TakeoverInput make_input(Notice notice) {
  return {.view = {.notice = notice, .days_since = 3, .days_left = 0}, .today = kToday};
}

}  // namespace

TEST_CASE("takeover.shows_a_due_reminder_or_heads_up") {
  CHECK(get_takeover_notice(make_input(Notice::reminder)) == Notice::reminder);
  CHECK(get_takeover_notice(make_input(Notice::heads_up)) == Notice::heads_up);
  CHECK(get_takeover_notice(make_input(Notice::none)) == Notice::none);
}

TEST_CASE("takeover.waits_for_the_clock_the_sleep_hours_and_a_session") {
  TakeoverInput input = make_input(Notice::reminder);
  input.today.reset();
  CHECK(get_takeover_notice(input) == Notice::none);
  input = make_input(Notice::reminder);
  input.is_sleep_hours = true;
  CHECK(get_takeover_notice(input) == Notice::none);
  input = make_input(Notice::reminder);
  input.is_session_active = true;
  CHECK(get_takeover_notice(input) == Notice::none);
}

TEST_CASE("takeover.a_dismissal_holds_that_notice_on_that_day_only") {
  TakeoverInput input = make_input(Notice::reminder);
  input.dismissed = Dismissal{kToday, Notice::reminder};
  CHECK(get_takeover_notice(input) == Notice::none);
  input.dismissed = Dismissal{kToday - 1, Notice::reminder};  // yesterday's: today's shows
  CHECK(get_takeover_notice(input) == Notice::reminder);
  input.dismissed = Dismissal{kToday, Notice::heads_up};  // another notice the same day: it shows
  CHECK(get_takeover_notice(input) == Notice::reminder);
}

TEST_CASE("takeover.dismissal_text_round_trips") {
  CHECK(reminder::encode_dismissal({kToday, Notice::reminder}) == "2026-12-28 reminder");
  CHECK(reminder::encode_dismissal({kToday, Notice::heads_up}) == "2026-12-28 heads_up");
  CHECK(reminder::encode_dismissal({kToday, Notice::none}).empty());
  CHECK(reminder::decode_dismissal("2026-12-28 reminder") == Dismissal{kToday, Notice::reminder});
  CHECK(reminder::decode_dismissal("2026-12-28 heads_up") == Dismissal{kToday, Notice::heads_up});
  for (const char* junk : {"", "2026-12-28", "2026-12-28 none", "2026-13-01 reminder", "garbage reminder",
                           "2026-12-28  reminder"}) {
    CAPTURE(junk);
    CHECK_FALSE(reminder::decode_dismissal(junk).has_value());
  }
  CHECK(reminder::parse_day("2026-12-24") == calendar::Date{2026, 12, 24});
  CHECK(reminder::format_day({2026, 1, 5}) == "2026-01-05");
}
