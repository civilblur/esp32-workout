// app::HaStatsWatch (app/service/ha_stats_watch.h): the stats follow the store, the minute tick and a refusal reaches
// the page; nothing goes to the notify action any more (owner 2026-12-28: the reminder is the board's takeover). Over
// a real reminder::HaStatsSender on a fake connection.
#include "app/service/ha_stats_watch.h"

#include <doctest/doctest.h>

#include <memory>
#include <string>

#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"
#include "history_test_support.h"

using home_assistant::HaStatus;
using namespace test_support;

namespace {

constexpr int64_t kMinuteMs = 60'000;

struct Rig {
  FakeHaConnection connection;
  MemoryKvStore store;
  FakeScheduler scheduler;
  history::TrainingState state = make_seed_state();
  int64_t now_ms = 0;
  bool is_approximate = false;
  int32_t refused_count = 0;
  std::unique_ptr<reminder::HaStatsSender> notifier;
  std::unique_ptr<app::HaStatsWatch> notices;

  // The last training day `days_ago` before 24 December; remind after 3 days, heads-up 1 day before.
  explicit Rig(int32_t days_ago, int32_t hour = 12) : now_ms(make_december_ms(24, hour)) {
    state.settings.remind_after_days = 3;
    state.settings.heads_up_days = 1;
    const auto exercise = state.exercises.front().id;
    add_set(state, add_session(state, make_december_ms(24 - days_ago, 8)), exercise, make_december_ms(24 - days_ago, 8));
    notifier = std::make_unique<reminder::HaStatsSender>(connection, store);
    notices = std::make_unique<app::HaStatsWatch>(
        app::HaStatsWatchPorts{
            .get_state = [this]() -> const history::TrainingState& { return state; },
            .scheduler = scheduler,
            .record_time = [this] { return journal::RecordTime{.unix_ms = now_ms, .is_approximate = is_approximate}; },
            .on_stats_refused = [this] { ++refused_count; },
            .log = {}},
        *notifier);
  }

  void advance(int64_t ms) {
    now_ms += ms;
    scheduler.advance_ms(static_cast<uint32_t>(ms));
  }

  // As app_main's forward.
  void connect() {
    connection.set_status(HaStatus::connected);
    notifier->on_connected();
  }

  size_t count_posts(std::string_view path) const {
    size_t count = 0;
    for (const auto& post : connection.posts) count += post.path == path ? 1 : 0;
    return count;
  }
  // Every post on its way, the ones its answers bring too.
  void answer_all(const shared::Result<std::vector<uint8_t>>& result = std::vector<uint8_t>{}) {
    for (size_t i = 0; i < connection.posts.size(); ++i) {
      auto on_done = std::move(connection.posts[i].on_done);
      if (on_done) on_done(result);
    }
  }
};

}  // namespace

TEST_CASE("ha_stats_watch: a reminder day sends no notification, only the stats") {
  Rig rig(3);  // the reminder is due
  rig.notices->start();
  rig.connect();
  rig.answer_all();
  rig.advance(24 * 60 * kMinuteMs);
  rig.notices->refresh();
  rig.answer_all();
  for (const auto& post : rig.connection.posts) CHECK(post.path.starts_with("/api/states/sensor.workout_"));
}

TEST_CASE("ha_stats_watch: the stats follow the store and a refusal reaches the page") {
  Rig rig(3);
  rig.notices->start();
  rig.connect();
  rig.answer_all();
  REQUIRE(rig.count_posts("/api/states/sensor.workout_week") == 1);
  // Monday the 21st is this week's one training day.
  CHECK(rig.connection.posts.back().json_body ==
        R"({"state":"1","attributes":{"target":2,"fulfilled":false,"friendly_name":"Workouts this week"}})");
  // A session's first set today.
  add_set(rig.state, add_session(rig.state, rig.now_ms), rig.state.exercises.front().id, rig.now_ms);
  rig.notices->refresh();
  CHECK(rig.count_posts("/api/states/sensor.workout_last_session") == 2);
  CHECK(rig.count_posts("/api/states/sensor.workout_week") == 1);  // after the last session's answer
  rig.answer_all(std::unexpected(shared::Error::forbidden));
  CHECK(rig.refused_count == 1);
  CHECK(rig.notifier->is_stats_refused());
  CHECK(rig.count_posts("/api/states/sensor.workout_week") == 1);
}

TEST_CASE("ha_stats_watch: the week sensor follows a new week and a clock that becomes set") {
  Rig rig(3);
  rig.is_approximate = true;  // the clock not set yet
  rig.notices->start();
  rig.connect();
  rig.answer_all();
  CHECK(rig.count_posts("/api/states/sensor.workout_last_session") == 1);
  CHECK(rig.count_posts("/api/states/sensor.workout_week") == 0);
  rig.is_approximate = false;  // SNTP: not a store change
  rig.advance(kMinuteMs);
  rig.answer_all();
  REQUIRE(rig.count_posts("/api/states/sensor.workout_week") == 1);
  CHECK(rig.connection.posts.back().json_body.starts_with(R"({"state":"1",)"));
  rig.advance(30 * kMinuteMs);  // nothing changed: nothing posted
  CHECK(rig.count_posts("/api/states/sensor.workout_week") == 1);
  // Thursday 12:31 to Monday 28 December 00:01: a new week, no training day in it yet.
  rig.advance((3 * 24 + 11) * 60 * kMinuteMs + 30 * kMinuteMs);
  rig.answer_all();
  REQUIRE(rig.count_posts("/api/states/sensor.workout_week") == 2);
  CHECK(rig.connection.posts.back().json_body.starts_with(R"({"state":"0",)"));
  CHECK(rig.count_posts("/api/states/sensor.workout_last_session") == 1);
}

TEST_CASE("ha_stats_watch: freed, it gives the sender's slots back and its ticks do nothing") {
  Rig rig(3);
  rig.notices->start();
  rig.notices.reset();
  CHECK_FALSE(rig.notifier->make_stats);
  CHECK_FALSE(rig.notifier->on_stats_refused);
  rig.connection.status = HaStatus::connected;
  rig.advance(2 * kMinuteMs);
  CHECK(rig.connection.posts.empty());
}
