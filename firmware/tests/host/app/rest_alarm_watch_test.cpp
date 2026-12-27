// app::RestAlarmWatch and app/model/running_rest.h (ruling R56; review fixes of task 6c-6b): the running session's
// rest end fires the alert wake and the rest alarm on Home Assistant whatever screen shows, once per rest; a rest cut
// short sends nothing; +1 MIN moves the end; Alarm stops after gives the alert wake's length; the message names what
// comes next. Over a real home_assistant::RestAlarmSender on a fake connection.
#include "app/service/rest_alarm_watch.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "app/model/running_rest.h"
#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"
#include "history_test_support.h"

using home_assistant::HaStatus;
using namespace test_support;

namespace {

// What the watch asks of the screen.
struct FakeScreen final : display::ScreenControl {
  std::vector<int64_t> alert_lengths;
  void set_kept_on(bool) override {}
  void start_alert_wake(int64_t length_ms) override { alert_lengths.push_back(length_ms); }
  bool is_sleep_hours() const override { return false; }
};

// A routine of two exercises (Bench press, Rows; 3 sets, 90 s), a session of it, the Speaker alarm on.
struct Rig {
  FakeHaConnection connection;
  FakeScheduler scheduler;
  MemoryKvStore store;
  FakeScreen screen;
  history::TrainingState state = make_seed_state();
  int64_t now_ms = make_december_ms(24, 9);
  journal::RecordId routine_id;
  journal::RecordId bench;
  journal::RecordId rows;
  journal::RecordId session_id;
  home_assistant::RestAlarmSender sender{connection, scheduler};
  std::unique_ptr<app::RestAlarmWatch> watch;

  Rig() {
    routine_id = add_routine(state, {exercises::MuscleGroup::chest, exercises::MuscleGroup::back});
    bench = state.routines.back().entries[0].exercise_id;
    rows = state.routines.back().entries[1].exercise_id;
    state.exercises[state.exercises.size() - 2].name = "Bench press";
    state.exercises.back().name = "Rows";
    session_id = add_session(state, now_ms, routine_id, -1);
    home_assistant::HaSettings settings;
    settings.ha_rest_alarm = home_assistant::HaRestAlarm::speaker;
    settings.media_player = home_assistant::EntityOption{.entity_id = "media_player.living_room", .name = "Speaker"};
    settings.ha_rest_alarm_voice = home_assistant::EntityOption{.entity_id = "tts.piper", .name = "Piper"};
    journal::Record record;
    record.kind = journal::RecordKind::ha_settings;
    record.data = home_assistant::encode_ha_settings(settings);
    state.ha_settings = record;
    connection.status = HaStatus::connected;
    watch = std::make_unique<app::RestAlarmWatch>(app::RestAlarmWatchPorts{
        .get_state = [this]() -> const history::TrainingState& { return state; },
        .store = store,
        .scheduler = scheduler,
        .record_time = [this] { return journal::RecordTime{.unix_ms = now_ms, .is_approximate = false}; },
        .screen = screen,
        .sender = &sender,
        .log = {}});
  }

  // A set now, then the store change AppController passes on.
  void log_set(const journal::RecordId& exercise) {
    add_set(state, session_id, exercise, now_ms);
    watch->refresh();
  }

  // The wall clock and the scheduler move together, job by job.
  void advance(int64_t ms) {
    const uint64_t target = scheduler.get_now_ms() + static_cast<uint64_t>(ms);
    while (const auto next = scheduler.get_next_due_ms()) {
      if (*next > target) break;
      const uint64_t step = *next - scheduler.get_now_ms();
      now_ms += static_cast<int64_t>(step);
      scheduler.advance_ms(static_cast<uint32_t>(step));
    }
    now_ms += static_cast<int64_t>(target - scheduler.get_now_ms());
    scheduler.advance_ms(static_cast<uint32_t>(target - scheduler.get_now_ms()));
  }

  size_t count_announcements() const {
    size_t count = 0;
    for (const auto& post : connection.posts) count += post.path == home_assistant::kPlayMediaPath ? 1 : 0;
    return count;
  }
};

}  // namespace

TEST_CASE("rest_alarm_watch: the rest's end fires whatever screen shows, once") {
  Rig rig;  // no session screen at all: the watch alone
  rig.log_set(rig.bench);
  rig.advance(89'999);
  CHECK(rig.screen.alert_lengths.empty());
  CHECK(rig.count_announcements() == 0);
  rig.advance(1);
  CHECK(rig.screen.alert_lengths == std::vector<int64_t>{10'000});  // Alarm stops after: 10 s
  CHECK(rig.count_announcements() == 1);
  // Seen again (a store change, the session screen opened again): not twice.
  rig.watch->refresh();
  rig.advance(60'000);
  rig.watch->refresh();
  CHECK(rig.screen.alert_lengths.size() == 1);
  CHECK(rig.count_announcements() == 1);
}

TEST_CASE("rest_alarm_watch: a rest cut short by a set sends nothing; the next one does") {
  Rig rig;
  rig.log_set(rig.bench);
  rig.advance(30'000);
  rig.log_set(rig.bench);  // set 2 before the rest ran out
  rig.advance(60'001);     // the first rest's end has passed
  CHECK(rig.screen.alert_lengths.empty());
  CHECK(rig.count_announcements() == 0);
  rig.advance(30'000);  // the second rest's end
  CHECK(rig.count_announcements() == 1);
}

TEST_CASE("rest_alarm_watch: an undone set takes its rest with it") {
  Rig rig;
  rig.log_set(rig.bench);
  rig.advance(10'000);
  rig.state.sets.back().is_hidden = true;  // UNDO
  rig.watch->refresh();
  rig.advance(120'000);
  CHECK(rig.screen.alert_lengths.empty());
  CHECK(rig.count_announcements() == 0);
}

TEST_CASE("rest_alarm_watch: +1 MIN moves the end; nothing at the old one") {
  Rig rig;
  rig.log_set(rig.bench);
  rig.advance(30'000);
  (void)rig.store.write_string(app::kRestExtraKey,
                               app::format_rest_extra({.set_id = rig.state.sets.back().id, .seconds = 60}));
  rig.watch->refresh();  // the session screen's on_rest_changed
  rig.advance(60'000);   // the old end (90 s)
  CHECK(rig.count_announcements() == 0);
  rig.advance(59'999);
  CHECK(rig.count_announcements() == 0);
  rig.advance(1);  // 150 s
  CHECK(rig.count_announcements() == 1);
}

TEST_CASE("rest_alarm_watch: +1 MIN without a refresh still moves the end at the old one") {
  Rig rig;
  rig.log_set(rig.bench);
  (void)rig.store.write_string(app::kRestExtraKey,
                               app::format_rest_extra({.set_id = rig.state.sets.back().id, .seconds = 60}));
  rig.advance(90'000);
  CHECK(rig.count_announcements() == 0);
  rig.advance(60'000);
  CHECK(rig.count_announcements() == 1);
}

TEST_CASE("rest_alarm_watch: Alarm stops after gives the alert wake's length; Never waits for a touch") {
  for (const auto& [stop_s, length_ms] : std::vector<std::pair<int32_t, int64_t>>{
           {5, 5'000}, {10, 10'000}, {30, 30'000}, {0, display::kAlertUntilTouch}}) {
    CAPTURE(stop_s);
    Rig rig;
    rig.state.settings.rest_alarm_stop_s = stop_s;
    rig.log_set(rig.bench);
    rig.advance(90'000);
    CHECK(rig.screen.alert_lengths == std::vector<int64_t>{length_ms});
  }
}

TEST_CASE("rest_alarm_watch: a rest seen long after its end (a restart) gets nothing") {
  Rig rig;
  add_set(rig.state, rig.session_id, rig.bench, rig.now_ms);
  rig.now_ms += 90'000 + home_assistant::kRestAlarmLateMs + 1;  // the board was off meanwhile
  rig.watch->refresh();
  CHECK(rig.screen.alert_lengths.empty());
  CHECK(rig.count_announcements() == 0);
}

TEST_CASE("rest_alarm_watch: the message names what comes next, past an exercise's last set the next one") {
  Rig rig;
  rig.log_set(rig.bench);
  rig.advance(90'000);
  REQUIRE(rig.count_announcements() == 1);
  CHECK(rig.connection.posts.back().json_body.find("Bench%20press%2C%20set%202.") != std::string::npos);
  rig.log_set(rig.bench);
  rig.advance(90'000);
  rig.log_set(rig.bench);  // the last of 3
  rig.advance(90'000);
  REQUIRE(rig.count_announcements() == 3);
  CHECK(rig.connection.posts.back().json_body.find("Rows%2C%20set%201.") != std::string::npos);
}

TEST_CASE("rest_alarm_watch: after the routine's last set, no rest alarm on Home Assistant") {
  Rig rig;
  for (int i = 0; i < 3; ++i) {
    rig.log_set(rig.bench);
    rig.advance(90'000);
  }
  for (int i = 0; i < 2; ++i) {
    rig.log_set(rig.rows);
    rig.advance(90'000);
  }
  REQUIRE(rig.count_announcements() == 5);
  rig.log_set(rig.rows);  // the routine's last planned set
  rig.advance(90'000);
  CHECK(rig.count_announcements() == 5);              // nothing names a set the routine doesn't have
  CHECK(rig.screen.alert_lengths.size() == 6);        // the board's own alert wake still ends the rest
  const auto rest = app::find_running_rest(rig.state, rig.now_ms, std::nullopt);
  REQUIRE(rest.has_value());
  CHECK_FALSE(rest->has_next);
}

TEST_CASE("rest_alarm_watch: a session without a routine keeps naming the exercise's next set") {
  Rig rig;
  rig.state.sessions.back().routine_id = std::nullopt;  // a free session
  for (int i = 0; i < 4; ++i) {  // past the exercise's 3 sets
    rig.log_set(rig.rows);
    rig.advance(90'000);
  }
  CHECK(rig.count_announcements() == 4);
  CHECK(rig.connection.posts.back().json_body.find("Rows%2C%20set%205.") != std::string::npos);
}

TEST_CASE("running_rest: the end, the rest's source and +1 MIN's extra") {
  Rig rig;
  CHECK_FALSE(app::find_running_rest(rig.state, rig.now_ms, std::nullopt).has_value());  // no set yet
  add_set(rig.state, rig.session_id, rig.rows, rig.now_ms);
  std::optional<app::RunningRest> rest = app::find_running_rest(rig.state, rig.now_ms, std::nullopt);
  REQUIRE(rest.has_value());
  CHECK(rest->ends_at_ms == rig.now_ms + 90'000);
  CHECK(rest->exercise_name == "Rows");
  CHECK(rest->set_number == 2);
  const app::RestExtra extra{.set_id = rig.state.sets.back().id, .seconds = 120};
  CHECK(app::find_running_rest(rig.state, rig.now_ms, extra)->ends_at_ms == rig.now_ms + 210'000);
  CHECK(app::find_running_rest(rig.state, rig.now_ms, app::RestExtra{.set_id = rig.bench, .seconds = 60})->ends_at_ms ==
        rig.now_ms + 90'000);  // another set's extra
  rig.state.routines.back().entries[1].rest_s = 0;  // no rest
  CHECK_FALSE(app::find_running_rest(rig.state, rig.now_ms, std::nullopt).has_value());
  // The session over (past the session gap): no rest.
  rig.state.routines.back().entries[1].rest_s = 90;
  CHECK_FALSE(app::find_running_rest(rig.state, rig.now_ms + 3 * 60 * 60'000, std::nullopt).has_value());
}

TEST_CASE("running_rest: +1 MIN's stored text") {
  const app::RestExtra extra{.set_id = make_id(7), .seconds = 120};
  const auto parsed = app::parse_rest_extra(app::format_rest_extra(extra));
  REQUIRE(parsed.has_value());
  CHECK(parsed->set_id == extra.set_id);
  CHECK(parsed->seconds == 120);
  for (const char* text : {"", "nonsense", "0123 60", "0123456789abcdef0123456789abcdef 0",
                           "0123456789abcdef0123456789abcdef x"}) {
    CAPTURE(text);
    CHECK_FALSE(app::parse_rest_extra(text).has_value());
  }
}
