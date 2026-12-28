// app::ReminderTakeover (app/service/reminder_takeover.h): when the reminder takeover shows (owner 2026-12-28): due,
// dismissed and kept across a restart, the sleep hours, presence, a session, a set logged, and never the journal.
#include "app/service/reminder_takeover.h"

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"
#include "history_test_support.h"

using reminder::Notice;
using namespace test_support;

namespace {

constexpr int64_t kMinuteMs = 60'000;

struct FakeScreen final : display::ScreenControl {
  std::vector<int64_t> alert_lengths;
  bool is_sleep = false;
  void set_kept_on(bool) override {}
  void start_alert_wake(int64_t length_ms) override { alert_lengths.push_back(length_ms); }
  bool is_sleep_hours() const override { return is_sleep; }
};

// A store whose writes fail (a full NVS).
struct FailingKvStore final : shared::KvStore {
  shared::Result<std::string> read_string(std::string_view) const override {
    return std::unexpected(shared::Error::not_found);
  }
  shared::Result<void> write_string(std::string_view, std::string_view) override {
    return std::unexpected(shared::Error::storage_failed);
  }
  shared::Result<void> erase_key(std::string_view) override { return {}; }
  shared::Result<void> erase_all_keys() override { return {}; }
  bool is_empty() const override { return true; }
};

struct Rig {
  FakeScheduler scheduler;
  FakeScreen screen;
  MemoryKvStore memory_store;
  shared::KvStore* store = &memory_store;
  history::TrainingState state = make_seed_state();
  int64_t now_ms = 0;
  bool is_approximate = false;
  bool is_vacant = false;
  bool is_session_screen_up = false;
  std::vector<reminder::ReminderView> shown;  // every show
  int32_t hide_count = 0;
  bool is_up = false;
  std::vector<std::string> log;
  std::unique_ptr<app::ReminderTakeover> takeover;

  // The last training day `days_ago` before 24 December at `hour`; remind after 3 days, heads-up 1 day before.
  explicit Rig(int32_t days_ago, int32_t hour = 12) : now_ms(make_december_ms(24, hour)) {
    state.settings.remind_after_days = 3;
    state.settings.heads_up_days = 1;
    add_training_day(24 - days_ago);
  }

  void add_training_day(int32_t december_day) {
    const int64_t at_ms = make_december_ms(december_day, 8);
    add_set(state, add_session(state, at_ms), state.exercises.front().id, at_ms);
  }

  // A start: a new takeover on the same NVS `reminder`.
  void boot() {
    takeover = std::make_unique<app::ReminderTakeover>(app::ReminderTakeoverPorts{
        .get_state = [this]() -> const history::TrainingState& { return state; },
        .scheduler = scheduler,
        .record_time = [this] { return journal::RecordTime{.unix_ms = now_ms, .is_approximate = is_approximate}; },
        .screen = screen,
        .store = *store,
        .is_vacant = [this] { return is_vacant; },
        .is_session_screen_up = [this] { return is_session_screen_up; },
        .show =
            [this](const reminder::ReminderView& view) {
              shown.push_back(view);
              is_up = true;
            },
        .hide =
            [this] {
              ++hide_count;
              is_up = false;
            },
        .log = [this](std::string_view line) { log.emplace_back(line); }});
    takeover->start();
  }

  void advance(int64_t ms) {
    now_ms += ms;
    scheduler.advance_ms(static_cast<uint32_t>(ms));
  }
};

}  // namespace

TEST_CASE("reminder_takeover: a due reminder shows at start and wakes the screen until a touch") {
  Rig rig(3);
  rig.boot();
  CHECK(rig.is_up);
  REQUIRE(rig.shown.size() == 1);
  CHECK(rig.shown[0].notice == Notice::reminder);
  CHECK(rig.shown[0].days_since == 3);
  CHECK(rig.takeover->get_shown() == Notice::reminder);
  CHECK(rig.screen.alert_lengths == std::vector<int64_t>{display::kAlertUntilTouch});
  // Minutes go by: no second show, no second wake.
  rig.advance(10 * kMinuteMs);
  rig.takeover->refresh();
  CHECK(rig.shown.size() == 1);
  CHECK(rig.screen.alert_lengths.size() == 1);
}

TEST_CASE("reminder_takeover: nothing due, nothing shown; the heads-up shows on its day") {
  Rig none(1);
  none.boot();
  CHECK_FALSE(none.is_up);
  CHECK(none.screen.alert_lengths.empty());
  Rig heads_up(2);
  heads_up.boot();
  REQUIRE(heads_up.shown.size() == 1);
  CHECK(heads_up.shown[0].notice == Notice::heads_up);
}

TEST_CASE("reminder_takeover: dismissed, it stays away that day, across a restart, and comes back the next day") {
  Rig rig(3, 20);
  rig.boot();
  REQUIRE(rig.is_up);
  rig.takeover->dismiss();
  CHECK_FALSE(rig.is_up);
  CHECK(rig.takeover->get_shown() == Notice::none);
  CHECK(rig.memory_store.read_string(reminder::kDismissedKey).value_or("") == "2026-12-24 reminder");
  rig.advance(kMinuteMs);
  rig.boot();  // a restart the same day
  CHECK_FALSE(rig.is_up);
  CHECK(rig.shown.size() == 1);
  // Past local midnight (20:00 + 4 h 1 min), still no training: the reminder comes again.
  rig.advance(4 * 60 * kMinuteMs);
  CHECK(rig.is_up);
  CHECK(rig.shown.size() == 2);
  CHECK(rig.shown.back().days_since == 4);
  CHECK(rig.screen.alert_lengths.size() == 2);
}

TEST_CASE("reminder_takeover: a dismissal not saved still holds for the run") {
  Rig rig(3);
  FailingKvStore failing;
  rig.store = &failing;
  rig.boot();
  rig.takeover->dismiss();
  CHECK_FALSE(rig.is_up);
  rig.advance(5 * kMinuteMs);
  CHECK_FALSE(rig.is_up);
  CHECK(rig.log.back() == "reminder takeover: reminder dismissed, not saved");
}

TEST_CASE("reminder_takeover: in the sleep hours it waits, and comes when they end") {
  Rig rig(3, 6);
  rig.screen.is_sleep = true;
  rig.boot();
  CHECK_FALSE(rig.is_up);
  CHECK(rig.screen.alert_lengths.empty());
  rig.advance(30 * kMinuteMs);
  CHECK_FALSE(rig.is_up);
  rig.screen.is_sleep = false;  // 07:00: the sleep hours are over
  rig.advance(kMinuteMs);
  CHECK(rig.is_up);
  CHECK(rig.screen.alert_lengths.size() == 1);
  // The sleep hours begin again with it up and not dismissed: it goes, and comes back after them.
  rig.screen.is_sleep = true;
  rig.advance(kMinuteMs);
  CHECK_FALSE(rig.is_up);
  rig.screen.is_sleep = false;
  rig.advance(kMinuteMs);
  CHECK(rig.is_up);
}

TEST_CASE("reminder_takeover: with the sleep schedule off it shows right after local midnight") {
  Rig rig(2, 23);  // 23:00, two days on: the heads-up; at midnight, three days: the reminder
  rig.boot();
  REQUIRE(rig.shown.size() == 1);
  rig.takeover->dismiss();
  rig.advance(60 * kMinuteMs);  // 00:00 on the 25th
  REQUIRE(rig.is_up);
  CHECK(rig.shown.back().notice == Notice::reminder);
  CHECK(rig.screen.alert_lengths.size() == 2);
}

TEST_CASE("reminder_takeover: in an empty room it shows without waking the screen") {
  Rig rig(3);
  rig.is_vacant = true;
  rig.boot();
  CHECK(rig.is_up);  // there when someone comes back (their arrival wakes the screen)
  CHECK(rig.screen.alert_lengths.empty());
  CHECK(rig.log.back() == "reminder takeover: reminder, the room empty: no wake");
}

TEST_CASE("reminder_takeover: it waits while the session screen is up or a session runs") {
  Rig rig(3);
  rig.is_session_screen_up = true;
  rig.boot();
  CHECK_FALSE(rig.is_up);
  rig.is_session_screen_up = false;  // ‹ HOME
  rig.takeover->refresh();
  CHECK(rig.is_up);

  // Up, then the session screen opens (it cannot from under it on the board; the rule still holds): it goes.
  rig.is_session_screen_up = true;
  rig.takeover->refresh();
  CHECK_FALSE(rig.is_up);
  rig.is_session_screen_up = false;

  // A session that runs past midnight: the reminder after 1 day is due on the 25th, while its sets still come.
  Rig running(3);
  running.state.settings.remind_after_days = 1;
  running.state.settings.heads_up_days = 0;
  const int64_t started_ms = make_december_ms(24, 23, 30);
  add_set(running.state, add_session(running.state, started_ms), running.state.exercises.front().id,
          make_december_ms(24, 23, 40));
  running.now_ms = make_december_ms(25, 0, 10);
  running.boot();
  CHECK_FALSE(running.is_up);
  running.advance(80 * kMinuteMs);  // 01:30: the last set 110 min ago, the session gap is 120
  CHECK_FALSE(running.is_up);
  running.advance(11 * kMinuteMs);  // 01:41: the session is over
  CHECK(running.is_up);
}

TEST_CASE("reminder_takeover: a set logged (here or on the web) closes it; another kind replaces it") {
  Rig rig(3);
  rig.boot();
  REQUIRE(rig.is_up);
  rig.add_training_day(24);  // a pulled set from the web
  rig.takeover->refresh();
  CHECK_FALSE(rig.is_up);
  CHECK(rig.hide_count == 1);
  CHECK(rig.log.back() == "reminder takeover: gone");

  Rig kinds(2, 23);
  kinds.boot();
  REQUIRE(kinds.shown.back().notice == Notice::heads_up);
  kinds.advance(60 * kMinuteMs);  // not dismissed: midnight brings the reminder in its place, with its own wake
  CHECK(kinds.shown.back().notice == Notice::reminder);
  CHECK(kinds.screen.alert_lengths.size() == 2);
}

TEST_CASE("reminder_takeover: nothing while the clock is not set") {
  Rig rig(3);
  rig.is_approximate = true;
  rig.boot();
  CHECK_FALSE(rig.is_up);
  rig.is_approximate = false;  // SNTP
  rig.advance(kMinuteMs);
  CHECK(rig.is_up);
}

TEST_CASE("reminder_takeover: dismiss with nothing up does nothing; freed, its ticks do nothing") {
  Rig rig(1);
  rig.boot();
  rig.takeover->dismiss();
  CHECK(rig.memory_store.get_write_count() == 0);
  rig.takeover.reset();
  rig.state.settings.remind_after_days = 1;  // due now, but nobody looks
  rig.advance(5 * kMinuteMs);
  CHECK(rig.shown.empty());
}
