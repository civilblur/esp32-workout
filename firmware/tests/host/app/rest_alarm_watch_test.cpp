// app::RestAlarmWatch and app/model/running_rest.h (ruling R56; review fixes of task 6c-6b): the running session's
// rest end fires the alert wake and the rest alarm on Home Assistant whatever screen shows, once per rest; a rest cut
// short sends nothing; +1 MIN moves the end (the session record's rest end, task 6c-8: a pulled `rest` from the web
// too); Alarm stops after gives the alert wake's length; the message names what comes next. Over a real
// home_assistant::RestAlarmSender on a fake connection; the record path over the real store and journal.
#include "app/service/rest_alarm_watch.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "app/model/running_rest.h"
#include "app/service/rest_minute.h"
#include "demo/memory_journal_files.h"
#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "history/service/training_store.h"
#include "history_test_support.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "live_fixture_support.h"
#include "session/model/rest_timer.h"
#include "session/model/session_record.h"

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
    set_alarm(home_assistant::HaRestAlarm::speaker);
    connection.status = HaStatus::connected;
    sender.get_server_url = [] { return std::string("http://192.168.8.178:8787"); };
    watch = std::make_unique<app::RestAlarmWatch>(app::RestAlarmWatchPorts{
        .get_state = [this]() -> const history::TrainingState& { return state; },
        .scheduler = scheduler,
        .record_time = [this] { return journal::RecordTime{.unix_ms = now_ms, .is_approximate = false}; },
        .screen = screen,
        .sender = &sender,
        .log = {}});
  }

  void set_alarm(home_assistant::HaRestAlarm alarm) {
    home_assistant::HaSettings settings;
    settings.ha_rest_alarm = alarm;
    settings.media_player = home_assistant::EntityOption{.entity_id = "media_player.living_room", .name = "Speaker"};
    settings.notify_action = "notify.mobile_app_phone";
    journal::Record record;
    record.kind = journal::RecordKind::ha_settings;
    record.data = home_assistant::encode_ha_settings(settings);
    state.ha_settings = record;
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
  // +1 MIN's session version: the record's rest end, 60 s past the old one.
  const session::LoggedSet& set = rig.state.sets.back();
  rig.state.sessions.back().rest = session::RestEnd{set.id, set.logged_at_ms + 150'000};
  rig.watch->refresh();  // the store change AppController passes on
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
  rig.state.sessions.back().rest = session::RestEnd{rig.state.sets.back().id, rig.now_ms + 150'000};
  rig.advance(90'000);
  CHECK(rig.count_announcements() == 0);
  rig.advance(60'000);
  CHECK(rig.count_announcements() == 1);
}

TEST_CASE("rest_alarm_watch: a rest end that names an earlier set is not this rest's") {
  Rig rig;
  rig.log_set(rig.bench);
  const journal::RecordId first = rig.state.sets.back().id;
  rig.state.sessions.back().rest = session::RestEnd{first, rig.now_ms + 150'000};
  rig.advance(30'000);
  rig.log_set(rig.bench);  // set 2: its own rest, 90 s
  rig.advance(90'000);
  CHECK(rig.count_announcements() == 1);
  CHECK(rig.screen.alert_lengths.size() == 1);
}

TEST_CASE("rest_alarm_watch: Alarm stops after gives the alert wake's length") {
  for (const auto& [stop_s, length_ms] : std::vector<std::pair<int32_t, int64_t>>{
           {5, 5'000}, {10, 10'000}, {30, 30'000}}) {
    CAPTURE(stop_s);
    Rig rig;
    rig.state.settings.rest_alarm_stop_s = stop_s;
    rig.log_set(rig.bench);
    rig.advance(90'000);
    CHECK(rig.screen.alert_lengths == std::vector<int64_t>{length_ms});
  }
}

TEST_CASE("rest_alarm_watch: the Speaker plays the record's rest alarm sound for Alarm stops after") {
  for (const auto& [rest_alarm, stop_s, url] : std::vector<std::tuple<std::string, int32_t, std::string>>{
           {R"({"rest_alarm":"bell"})", 30, "http://192.168.8.178:8787/api/v1/sounds/bell/30.wav"},
           {R"({"rest_alarm":"triple_beep"})", 5, "http://192.168.8.178:8787/api/v1/sounds/triple_beep/5.wav"},
           {R"({"rest_alarm":"gong"})", 10, "http://192.168.8.178:8787/api/v1/sounds/chime/10.wav"},
           {"{}", 0, "http://192.168.8.178:8787/api/v1/sounds/chime/30.wav"}}) {
    CAPTURE(rest_alarm);
    Rig rig;
    rig.state.settings.other_keys = rest_alarm;
    rig.state.settings.rest_alarm_stop_s = stop_s;
    rig.log_set(rig.bench);
    rig.advance(90'000);
    REQUIRE(rig.count_announcements() == 1);
    CHECK(rig.connection.posts.back().json_body ==
          R"({"entity_id":"media_player.living_room","media_content_id":")" + url +
              R"(","media_content_type":"music","announce":true})");
  }
  Rig rig;  // the web's REST ALARM Off: no sound to play
  rig.state.settings.other_keys = R"({"rest_alarm":"off"})";
  rig.log_set(rig.bench);
  rig.advance(90'000);
  CHECK(rig.count_announcements() == 0);
  CHECK(rig.screen.alert_lengths.size() == 1);  // the board's own alert wake still ends the rest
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
  rig.set_alarm(home_assistant::HaRestAlarm::notify);
  rig.log_set(rig.bench);
  rig.advance(90'000);
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts.back().json_body == R"({"message":"Rest over. Bench press, set 2."})");
  rig.log_set(rig.bench);
  rig.advance(90'000);
  rig.log_set(rig.bench);  // the last of 3
  rig.advance(90'000);
  REQUIRE(rig.connection.posts.size() == 3);
  CHECK(rig.connection.posts.back().json_body == R"({"message":"Rest over. Rows, set 1."})");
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
  const auto rest = app::find_running_rest(rig.state, rig.now_ms);
  REQUIRE(rest.has_value());
  CHECK_FALSE(rest->has_next);
}

TEST_CASE("rest_alarm_watch: a session without a routine keeps naming the exercise's next set") {
  Rig rig;
  rig.set_alarm(home_assistant::HaRestAlarm::notify);
  rig.state.sessions.back().routine_id = std::nullopt;  // a free session
  for (int i = 0; i < 4; ++i) {  // past the exercise's 3 sets
    rig.log_set(rig.rows);
    rig.advance(90'000);
  }
  CHECK(rig.connection.posts.size() == 4);
  CHECK(rig.connection.posts.back().json_body == R"({"message":"Rest over. Rows, set 5."})");
}

TEST_CASE("running_rest: the end, the rest's source and the record's rest end") {
  Rig rig;
  CHECK_FALSE(app::find_running_rest(rig.state, rig.now_ms).has_value());  // no set yet
  add_set(rig.state, rig.session_id, rig.rows, rig.now_ms);
  std::optional<app::RunningRest> rest = app::find_running_rest(rig.state, rig.now_ms);
  REQUIRE(rest.has_value());
  CHECK(rest->ends_at_ms == rig.now_ms + 90'000);
  CHECK(rest->exercise_name == "Rows");
  CHECK(rest->set_number == 2);
  // The session record's rest end, while it names the last set (session::get_rest_end_ms, the session screen's).
  rig.state.sessions.back().rest = session::RestEnd{rig.state.sets.back().id, rig.now_ms + 210'000};
  CHECK(app::find_running_rest(rig.state, rig.now_ms)->ends_at_ms == rig.now_ms + 210'000);
  rig.state.sessions.back().rest = session::RestEnd{rig.bench, rig.now_ms + 150'000};  // another set's
  CHECK(app::find_running_rest(rig.state, rig.now_ms)->ends_at_ms == rig.now_ms + 90'000);
  rig.state.sessions.back().rest.reset();
  rig.state.routines.back().entries[1].rest_s = 0;  // no rest
  CHECK_FALSE(app::find_running_rest(rig.state, rig.now_ms).has_value());
  // The session over (past the session gap): no rest.
  rig.state.routines.back().entries[1].rest_s = 90;
  CHECK_FALSE(app::find_running_rest(rig.state, rig.now_ms + 3 * 60 * 60'000).has_value());
}

TEST_CASE("running_rest: the last set is the last counted one (history::is_set_counted)") {
  Rig rig;
  add_set(rig.state, rig.session_id, rig.rows, rig.now_ms);
  add_set(rig.state, rig.session_id, rig.bench, rig.now_ms + 10'000);
  rig.state.exercises.erase(rig.state.exercises.end() - 2);  // Bench press gone: its set no longer counts
  const std::optional<app::RunningRest> rest = app::find_running_rest(rig.state, rig.now_ms + 10'000);
  REQUIRE(rest.has_value());
  CHECK(rest->set_id == rig.state.sets.front().id);
  CHECK(rest->ends_at_ms == rig.now_ms + 90'000);
}

namespace {

constexpr int64_t kStoreNow = journal::kBuildFloorUnixMs + 3'600'000;

journal::RecordId make_writer(char digit) { return journal::RecordId::parse_hex(std::string(32, digit)).value(); }

// The record path (task 6c-8): the watch over the real store and journal, refreshed at every store change as
// AppController's apply_training_change does (a pulled version included). The alert wake only (no sender).
struct StoreRig {
  demo::MemoryJournalFiles files;
  FakeScheduler scheduler;
  journal::Journal journal{files, false};
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};
  FakeScreen screen;
  int64_t now_ms = kStoreNow;
  std::unique_ptr<app::RestAlarmWatch> watch;
  int64_t first_end_ms = 0;  // the logged set's rest end before any +1 MIN

  StoreRig() {
    history::load_seeds(store);
    REQUIRE(journal.open([] { return make_writer('d'); },
                         [this](const journal::Record& record) { store.apply(record); })
                .has_value());
    store.finish_load();
    watch = std::make_unique<app::RestAlarmWatch>(app::RestAlarmWatchPorts{
        .get_state = [this]() -> const history::TrainingState& { return store.get_state(); },
        .scheduler = scheduler,
        .record_time = [this] { return journal::RecordTime{.unix_ms = now_ms, .is_approximate = false}; },
        .screen = screen,
        .sender = nullptr,
        .log = {}});
    store.on_changed = [this] { watch->refresh(); };
    const auto& routine = store.get_state().routines.front();
    store.log_set({.routine_id = routine.id,
                   .variant_index = 0,
                   .exercise_id = routine.entries.front().exercise_id,
                   .weight_g = 8000,
                   .reps = 10},
                  {now_ms, false}, [](auto) {});
    scheduler.run_due();
    REQUIRE(store.get_state().sets.size() == 1);
    const std::optional<app::RunningRest> rest = app::find_running_rest(store.get_state(), now_ms);
    REQUIRE(rest.has_value());
    first_end_ms = rest->ends_at_ms;
    REQUIRE(first_end_ms > now_ms + 60'000);
  }
  const session::Session& session() const { return store.get_state().sessions.at(0); }
  const session::LoggedSet& last() const { return store.get_state().sets.back(); }

  // The session as the web app wrote it: another writer's version of this device's record, pulled by sync.
  // The web's +1 MIN as a rest change for the last set; `is_hidden`: a newer version that takes it back.
  void pull_rest_change(int64_t changed_at_ms, bool is_hidden) {
    const session::RestChange change{.id = test_support::make_id(77), .session_id = session().id, .set_id = last().id,
                                     .add_ms = 60'000};
    journal::Record record{.id = change.id, .kind = journal::RecordKind::rest_change, .changed_at_ms = changed_at_ms,
                           .writer = make_writer('e'), .is_hidden = is_hidden,
                           .data = session::encode_rest_change_data(change)};
    record.kind_name = "rest_change";
    store.store_pulled({record}, [](auto) {});
    scheduler.run_due();
  }
  void pull_rest(int64_t ends_at_ms) {
    session::Session changed = session();
    changed.rest = session::RestEnd{last().id, ends_at_ms};
    journal::Record record{.id = changed.id, .kind = journal::RecordKind::session, .changed_at_ms = now_ms,
                           .writer = make_writer('e'), .data = session::encode_session_data(changed)};
    record.kind_name = "session";
    store.store_pulled({record}, [](auto) {});
    scheduler.run_due();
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
};

}  // namespace

TEST_CASE("rest_alarm_watch: a pulled rest end (the web's +1 MIN) moves the alarm") {
  StoreRig rig;
  rig.advance(30'000);
  rig.pull_rest(rig.first_end_ms + 60'000);
  REQUIRE(rig.session().rest.has_value());
  rig.advance(rig.first_end_ms - rig.now_ms);  // the old end
  CHECK(rig.screen.alert_lengths.empty());
  rig.advance(59'999);
  CHECK(rig.screen.alert_lengths.empty());
  rig.advance(1);
  CHECK(rig.screen.alert_lengths.size() == 1);
}

// L3: a legacy rest end only lengthens; a rest change taken back (a newer hidden version) is how a rest gets shorter.
TEST_CASE("rest_alarm_watch: a pulled rest change taken back moves the alarm sooner") {
  StoreRig rig;
  rig.advance(10'000);
  rig.pull_rest_change(rig.now_ms, false);  // the web app's +1 MIN
  rig.advance(rig.first_end_ms - rig.now_ms);
  CHECK(rig.screen.alert_lengths.empty());  // moved a minute on
  rig.pull_rest_change(rig.now_ms, true);  // taken back: the end is the first one, already passed
  rig.advance(1);
  CHECK(rig.screen.alert_lengths.size() == 1);
  rig.advance(60'000);  // the minute it had: not a second time
  CHECK(rig.screen.alert_lengths.size() == 1);
}

TEST_CASE("rest_alarm_watch: a pulled legacy rest end sooner than the rest is not read") {
  StoreRig rig;
  rig.advance(10'000);
  rig.pull_rest(rig.now_ms + 5'000);  // an old web app's rest, shortened by a newer version
  rig.advance(5'000);
  CHECK(rig.screen.alert_lengths.empty());
  rig.advance(rig.first_end_ms - rig.now_ms);
  CHECK(rig.screen.alert_lengths.size() == 1);
}

TEST_CASE("rest_alarm_watch: +1 MIN on the board (a rest change) moves the alarm") {
  StoreRig rig;
  app::RestMinute minute{rig.store};
  rig.advance(30'000);
  std::optional<shared::Result<void>> answer;
  minute.tap(rig.session().id, rig.last().id, {rig.now_ms, false},
             [&](shared::Result<void> written) { answer = written; });
  rig.scheduler.run_due();
  REQUIRE(answer.has_value());
  REQUIRE(answer->has_value());
  REQUIRE(rig.store.get_state().find_rest_changes(rig.last().id).size() == 1);
  CHECK_FALSE(rig.session().rest.has_value());
  rig.advance(rig.first_end_ms - rig.now_ms);  // the old end
  CHECK(rig.screen.alert_lengths.empty());
  rig.advance(60'000);
  CHECK(rig.screen.alert_lengths.size() == 1);
}

// The shared live state fixture's end cases (L3), as the server and the web app run them: a session without a routine,
// one exercise whose rest is the case's, the case's sets and rest changes; the end at the last shown set + 1 ms.
TEST_CASE("rest_end.protocol_fixture_end_cases") {
  using namespace live_fixture;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, get(get_fixture(), "end_cases")) {
    CAPTURE(get_text(item, "name"));
    World world;
    const std::string e1 = hex("e", 1);
    const std::string s1 = hex("5", 1);
    world.store.apply(make_record(R"({"id":")" + e1 + R"(","kind":"exercise","changed_at_ms":1,"data":{"name":"Bench",)"
                                  R"("primary":"chest","secondary":[],"equipment":"barbell","sets":3,"reps":10,"rest_s":)" +
                                  std::to_string(get_ms(item, "rest_s")) + "}}"));
    std::string legacy;
    if (!is_null(item, "legacy")) legacy = R"(,"rest":)" + shared::to_json_text(*get(item, "legacy"));
    world.store.apply(make_record(R"({"id":")" + s1 + R"(","kind":"session","changed_at_ms":1,"data":{"routine_id":null,)"
                                  R"("variant":null,"started_at_ms":)" + std::to_string(kT0) +
                                  R"(,"day":"2026-12-21")" + legacy + "}}"));
    int64_t last_ms = 0;
    const cJSON* set = nullptr;
    cJSON_ArrayForEach(set, get(item, "sets")) {
      const int64_t at = get_ms(set, "logged_at_ms");
      const bool hidden = cJSON_IsTrue(get(set, "hidden"));
      if (!hidden) last_ms = std::max(last_ms, at);
      world.store.apply(make_record(R"({"id":")" + get_text(set, "id") + R"(","kind":"set","changed_at_ms":)" +
                                    std::to_string(at) + R"(,"hidden":)" + (hidden ? "true" : "false") +
                                    R"(,"data":{"session_id":")" + s1 + R"(","exercise_id":")" + e1 +
                                    R"(","set_no":1,"weight_g":50000,"reps":10,"logged_at_ms":)" + std::to_string(at) +
                                    "}}"));
    }
    const cJSON* change = nullptr;
    cJSON_ArrayForEach(change, get(item, "changes")) {
      world.store.apply(make_record(
          R"({"id":")" + get_text(change, "id") + R"(","kind":"rest_change","changed_at_ms":)" +
          std::to_string(get_ms(change, "changed_at_ms")) + R"(,"hidden":)" +
          (cJSON_IsTrue(get(change, "hidden")) ? "true" : "false") + R"(,"data":{"session_id":")" +
          get_text(change, "session_id") + R"(","set_id":")" + get_text(change, "set_id") + R"(","add_ms":)" +
          std::to_string(get_ms(change, "add_ms")) + "}}"));
    }
    const auto rest = app::find_running_rest(world.finish(), last_ms + 1);
    if (is_null(item, "end_ms")) {
      CHECK_FALSE(rest.has_value());
    } else {
      REQUIRE(rest.has_value());
      CHECK(rest->ends_at_ms == get_ms(item, "end_ms"));
    }
  }
}

TEST_CASE("rest alarm watch: a pulled rest change moves the end") {
  StoreRig rig;
  rig.advance(30'000);
  rig.pull_rest_change(rig.now_ms, false);  // the web app's +1 MIN
  CHECK(app::find_running_rest(rig.store.get_state(), rig.now_ms)->ends_at_ms == rig.first_end_ms + 60'000);
  rig.advance(rig.first_end_ms - rig.now_ms);
  CHECK(rig.screen.alert_lengths.empty());
  rig.advance(60'000);
  CHECK(rig.screen.alert_lengths.size() == 1);
}
