// app::HaNotices (app/service/ha_notices.h): when the day's reminder or heads-up goes to Home Assistant, with HOME
// not showing (ruling R34): on connect, at a store change, at the minute tick; the sleep hours wait; the stats follow
// the store. Over a real reminder::HaNotifier on a fake connection.
#include "app/service/ha_notices.h"

#include <doctest/doctest.h>

#include <memory>
#include <optional>
#include <string>

#include "fakes/fake_clock.h"
#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"
#include "history_test_support.h"

using home_assistant::HaStatus;
using namespace test_support;

namespace {

constexpr const char* kPhonePath = "/api/services/notify/mobile_app_phone";
constexpr int64_t kMinuteMs = 60'000;

struct Rig {
  FakeHaConnection connection;
  MemoryKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  history::TrainingState state = make_seed_state();
  int64_t now_ms = 0;
  bool is_approximate = false;
  bool is_sleep_hours = false;
  std::optional<std::string> notify_action = "notify.mobile_app_phone";
  int32_t refused_count = 0;
  std::unique_ptr<reminder::HaNotifier> notifier;
  std::unique_ptr<app::HaNotices> notices;

  // The last training day `days_ago` before 24 December; remind after 3 days, heads-up 1 day before.
  explicit Rig(int32_t days_ago, int32_t hour = 12) : now_ms(make_december_ms(24, hour)) {
    state.settings.remind_after_days = 3;
    state.settings.heads_up_days = 1;
    const auto exercise = state.exercises.front().id;
    add_set(state, add_session(state, make_december_ms(24 - days_ago, 8)), exercise, make_december_ms(24 - days_ago, 8));
    boot();
  }

  // A start: a new notifier and a new HaNotices on the same NVS `ha_notify`.
  void boot() {
    notices.reset();
    notifier = std::make_unique<reminder::HaNotifier>(connection, store, clock);
    notices = std::make_unique<app::HaNotices>(
        app::HaNoticesPorts{
            .get_state = [this]() -> const history::TrainingState& { return state; },
            .scheduler = scheduler,
            .record_time = [this] { return journal::RecordTime{.unix_ms = now_ms, .is_approximate = is_approximate}; },
            .is_sleep_hours = [this] { return is_sleep_hours; },
            .get_notify_action = [this] { return notify_action; },
            .on_stats_refused = [this] { ++refused_count; },
            .log = {}},
        *notifier);
  }

  void advance(int64_t ms) {
    now_ms += ms;
    clock.uptime_ms += ms;
    scheduler.advance_ms(static_cast<uint32_t>(ms));
  }

  // As app_main's forward, then AppController.
  void connect() {
    connection.set_status(HaStatus::connected);
    notifier->on_connected();
    notices->on_ha_status(HaStatus::connected);
  }

  size_t count_posts(std::string_view path) const {
    size_t count = 0;
    for (const auto& post : connection.posts) count += post.path == path ? 1 : 0;
    return count;
  }
  std::string get_message(size_t index) const { return connection.posts.at(index).json_body; }
  // Every post on its way, the ones its answers bring too.
  void answer_all(const shared::Result<std::vector<uint8_t>>& result = std::vector<uint8_t>{}) {
    for (size_t i = 0; i < connection.posts.size(); ++i) {
      auto on_done = std::move(connection.posts[i].on_done);
      if (on_done) on_done(result);
    }
  }
};

std::vector<std::string> get_notify_bodies(const Rig& rig) {
  std::vector<std::string> bodies;
  for (const auto& post : rig.connection.posts) {
    if (post.path == kPhonePath) bodies.push_back(post.json_body);
  }
  return bodies;
}

}  // namespace

TEST_CASE("ha_notices: connected at start sends the day's reminder with the banner's text") {
  Rig rig(3);
  rig.connection.status = HaStatus::connected;
  rig.notices->start();
  CHECK(get_notify_bodies(rig) == std::vector<std::string>{R"({"message":"Train today"})"});
}

TEST_CASE("ha_notices: Home Assistant down at the notice, connected later that day: one call") {
  Rig rig(3);
  rig.connection.status = HaStatus::unreachable;
  rig.notices->start();
  rig.advance(5 * kMinuteMs);
  CHECK(rig.count_posts(kPhonePath) == 0);
  rig.connect();
  rig.answer_all();
  rig.advance(10 * kMinuteMs);
  rig.notices->refresh();
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notices: connected the next day: the day before's notice is not sent") {
  Rig rig(2, 20);  // a heads-up on the 24th (Train by tomorrow)
  rig.connection.status = HaStatus::unreachable;
  rig.notices->start();
  rig.advance(6 * 60 * kMinuteMs);  // 02:00 on the 25th: the reminder's day
  rig.connect();
  CHECK(get_notify_bodies(rig) == std::vector<std::string>{R"({"message":"Train today"})"});
  CHECK_FALSE(rig.store.read_string("day_heads_up").has_value());
}

TEST_CASE("ha_notices: the minute tick sends a notice that comes with a new day") {
  Rig rig(2, 23);  // the heads-up's day
  rig.connection.status = HaStatus::connected;
  rig.notices->start();
  rig.answer_all();
  CHECK(get_notify_bodies(rig) == std::vector<std::string>{R"({"message":"Train by tomorrow"})"});
  rig.advance(61 * kMinuteMs);  // past midnight
  rig.answer_all();
  CHECK(get_notify_bodies(rig) ==
        std::vector<std::string>{R"({"message":"Train by tomorrow"})", R"({"message":"Train today"})"});
  rig.advance(60 * kMinuteMs);
  CHECK(rig.count_posts(kPhonePath) == 2);
}

TEST_CASE("ha_notices: the sleep hours wait; the notice goes when they are over") {
  Rig rig(3, 6);
  rig.is_sleep_hours = true;
  rig.connection.status = HaStatus::connected;
  rig.notices->start();
  rig.connect();
  rig.notices->refresh();
  rig.advance(30 * kMinuteMs);
  CHECK(rig.count_posts(kPhonePath) == 0);
  rig.is_sleep_hours = false;
  rig.advance(kMinuteMs);
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notices: a store change asks: a notify action picked later the same day") {
  Rig rig(3);
  rig.notify_action.reset();
  rig.connection.status = HaStatus::connected;
  rig.notices->start();
  CHECK(rig.count_posts(kPhonePath) == 0);
  rig.notify_action = "notify.mobile_app_phone";
  rig.notices->refresh();
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notices: nothing while the clock is not set, or with no notice") {
  Rig rig(3);
  rig.is_approximate = true;
  rig.connection.status = HaStatus::connected;
  rig.notices->start();
  CHECK(rig.count_posts(kPhonePath) == 0);
  Rig fresh(0);
  fresh.connection.status = HaStatus::connected;
  fresh.notices->start();
  CHECK(fresh.count_posts(kPhonePath) == 0);
}

TEST_CASE("ha_notices: a failed send goes again at a minute tick") {
  Rig rig(3);
  rig.connection.status = HaStatus::connected;
  rig.notices->start();
  REQUIRE(rig.count_posts(kPhonePath) == 1);
  rig.answer_all(std::unexpected(shared::Error::network_unreachable));
  rig.notices->refresh();  // a store change at once: still in the gap
  CHECK(rig.count_posts(kPhonePath) == 1);
  rig.advance(2 * kMinuteMs);
  CHECK(rig.count_posts(kPhonePath) == 2);
}

TEST_CASE("ha_notices: the stats follow the store and a refusal reaches the page") {
  Rig rig(3);
  rig.notify_action.reset();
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

TEST_CASE("ha_notices: the week sensor follows a new week and a clock that becomes set") {
  Rig rig(3);
  rig.notify_action.reset();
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

TEST_CASE("ha_notices: a restart the same day sends nothing") {
  Rig rig(3);
  rig.connection.status = HaStatus::connected;
  rig.notices->start();
  rig.answer_all();
  REQUIRE(rig.count_posts(kPhonePath) == 1);
  rig.boot();  // a restart: new notifier and HaNotices, the same store
  rig.notices->start();
  rig.connect();
  rig.advance(10 * kMinuteMs);
  rig.notices->refresh();
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notices: freed, it gives the notifier's slots back and its ticks do nothing") {
  Rig rig(3);
  rig.notices->start();
  rig.notices.reset();
  CHECK_FALSE(rig.notifier->make_stats);
  CHECK_FALSE(rig.notifier->on_stats_refused);
  rig.connection.status = HaStatus::connected;
  rig.advance(2 * kMinuteMs);
  CHECK(rig.connection.posts.empty());
}
