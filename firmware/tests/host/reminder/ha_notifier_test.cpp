// reminder::HaNotifier (reminder/service/ha_notifier.h): the reminder and heads-up to Home Assistant's notify action
// once per day per kind, across a restart, and the stats sensors with their refusal (REQUIREMENTS T5, T7).
#include "reminder/service/ha_notifier.h"

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "fakes/fake_clock.h"
#include "fakes/fake_ha_connection.h"
#include "fakes/memory_kv_store.h"

using home_assistant::HaStatus;
using reminder::Notice;

namespace {

constexpr calendar::Date kDay{2026, 12, 24};
constexpr calendar::Date kNextDay{2026, 12, 25};
const std::optional<std::string> kPhone = "notify.mobile_app_phone";
constexpr const char* kPhonePath = "/api/services/notify/mobile_app_phone";
constexpr const char* kLastBody = R"({"state":"2026-12-24T09:41:00+01:00"})";
constexpr const char* kWeekBody = R"({"state":"1"})";

std::vector<uint8_t> ok() { return {}; }

// The device: NVS `ha_notify` kept across a restart (a new notifier on the same store).
struct Rig {
  FakeHaConnection connection;
  MemoryKvStore store;
  FakeClock clock;
  std::unique_ptr<reminder::HaNotifier> notifier;
  history::HaStats stats{kLastBody, kWeekBody};
  int32_t refused_count = 0;
  std::vector<std::string> log;

  Rig() { boot(); }

  void boot() {
    notifier = std::make_unique<reminder::HaNotifier>(connection, store, clock);
    notifier->make_stats = [this] { return stats; };
    notifier->on_stats_refused = [this] { ++refused_count; };
    notifier->log = [this](std::string_view line) { log.emplace_back(line); };
  }

  void connect() {
    connection.status = HaStatus::connected;
    notifier->on_connected();
  }

  // Answers every post on its way, oldest first.
  void answer_posts(const shared::Result<std::vector<uint8_t>>& result, size_t from = 0) {
    for (size_t i = from; i < connection.posts.size(); ++i) {
      auto on_done = std::move(connection.posts[i].on_done);
      if (on_done) on_done(result);
    }
  }

  size_t count_posts(std::string_view path) const {
    size_t count = 0;
    for (const auto& post : connection.posts) count += post.path == path ? 1 : 0;
    return count;
  }

  void remind(calendar::Date day = kDay, Notice notice = Notice::reminder) {
    notifier->on_notice(notice, "Train today", day, kPhone);
  }
};

}  // namespace

TEST_CASE("ha_notifier: notify once per day across restart") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.remind();
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].path == kPhonePath);
  CHECK(rig.connection.posts[0].json_body == R"({"message":"Train today"})");
  // The service's name is the owner's phone: the HTTP client logs this instead (http_log.h).
  CHECK(rig.connection.posts[0].log_path == "/api/services/notify/<redacted>");
  rig.answer_posts(ok());
  CHECK(rig.store.read_string("day_reminder").value_or("") == "2026-12-24");
  rig.remind();  // asked again the same run
  rig.boot();    // a restart: the same store
  rig.remind();
  CHECK(rig.connection.posts.size() == 1);
}

TEST_CASE("ha_notifier: Home Assistant down at the notice, connected later that day: one call") {
  Rig rig;
  rig.connection.status = HaStatus::unreachable;
  rig.remind();
  CHECK(rig.connection.posts.empty());
  rig.connection.status = HaStatus::connected;
  rig.notifier->make_stats = {};  // only the notice here
  rig.notifier->on_connected();
  rig.remind();  // the app asks again on the connect
  rig.remind();
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notifier: each kind once a day, and again the next day") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.remind(kDay, Notice::heads_up);
  rig.answer_posts(ok());
  rig.remind(kDay, Notice::reminder);
  rig.answer_posts(ok(), 1);
  CHECK(rig.store.read_string("day_heads_up").value_or("") == "2026-12-24");
  CHECK(rig.store.read_string("day_reminder").value_or("") == "2026-12-24");
  rig.remind(kNextDay, Notice::reminder);
  CHECK(rig.connection.posts.size() == 3);
  rig.notifier->on_notice(Notice::none, "", kNextDay, kPhone);
  CHECK(rig.connection.posts.size() == 3);
}

TEST_CASE("ha_notifier: a failed send is tried again a minute later, not at once") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.remind();
  rig.answer_posts(std::unexpected(shared::Error::network_unreachable));
  CHECK_FALSE(rig.store.read_string("day_reminder").has_value());
  rig.clock.uptime_ms += reminder::kNotifyRetryGapMs - 1;
  rig.remind();
  CHECK(rig.connection.posts.size() == 1);
  rig.clock.uptime_ms += 1;
  rig.remind();
  CHECK(rig.connection.posts.size() == 2);
  rig.answer_posts(ok(), 1);
  CHECK(rig.store.read_string("day_reminder").value_or("") == "2026-12-24");
}

TEST_CASE("ha_notifier: a connect ends the retry gap") {
  Rig rig;
  rig.notifier->make_stats = {};
  rig.connection.status = HaStatus::connected;
  rig.remind();
  rig.answer_posts(std::unexpected(shared::Error::network_unreachable));
  rig.notifier->on_connected();
  rig.remind();
  CHECK(rig.connection.posts.size() == 2);
}

TEST_CASE("ha_notifier: one send at a time per kind") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.remind();
  rig.remind();  // the first not answered yet
  CHECK(rig.connection.posts.size() == 1);
}

TEST_CASE("ha_notifier: no action, or one that is not notify.<name>, sends nothing") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  for (const std::optional<std::string>& action :
       {std::optional<std::string>{}, std::optional<std::string>{"notify."}, std::optional<std::string>{"script.x"},
        std::optional<std::string>{"notify.a/../b"}, std::optional<std::string>{"notify.a b"}}) {
    rig.notifier->on_notice(Notice::reminder, "Train today", kDay, action);
  }
  CHECK(rig.connection.posts.empty());
  CHECK(reminder::get_notify_service(kPhone) == "mobile_app_phone");
  CHECK(reminder::get_notify_service(std::string("notify.notify")) == "notify");
}

TEST_CASE("ha_notifier: the text is JSON-escaped and nothing logs the action or the text") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.notifier->on_notice(Notice::heads_up, R"(Say "hi")", kDay, kPhone);
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].json_body == R"({"message":"Say \"hi\""})");
  rig.answer_posts(ok());
  REQUIRE_FALSE(rig.log.empty());
  for (const std::string& line : rig.log) {
    CHECK(line.find("mobile_app_phone") == std::string::npos);
    CHECK(line.find("hi") == std::string::npos);
  }
}

TEST_CASE("ha_notifier: a stored day that is not a date is no send") {
  Rig rig;
  REQUIRE(rig.store.write_string("day_reminder", "garbage").has_value());
  rig.boot();
  rig.connection.status = HaStatus::connected;
  rig.remind();
  CHECK(rig.connection.posts.size() == 1);
  CHECK(reminder::parse_day("2026-12-24") == kDay);
  CHECK_FALSE(reminder::parse_day("2026-13-01").has_value());
  CHECK_FALSE(reminder::parse_day("2026-12-2").has_value());
}

TEST_CASE("ha_notifier: the stats go on every connect, with the bodies made then") {
  Rig rig;
  rig.connect();
  REQUIRE(rig.connection.posts.size() == 2);
  CHECK(rig.connection.posts[0].path == "/api/states/sensor.workout_last_session");
  CHECK(rig.connection.posts[0].json_body == kLastBody);
  CHECK(rig.connection.posts[1].path == "/api/states/sensor.workout_week");
  CHECK(rig.connection.posts[1].json_body == kWeekBody);
  CHECK(rig.connection.posts[0].log_path.empty());  // the device's own sensor ids: logged as they are
  rig.answer_posts(ok());
  rig.connect();  // again after a drop: sent again though unchanged
  CHECK(rig.connection.posts.size() == 4);
}

TEST_CASE("ha_notifier: a store change posts only the stats that changed, and none while not connected") {
  Rig rig;
  rig.notifier->on_session_changed();
  CHECK(rig.connection.posts.empty());
  rig.connect();
  rig.answer_posts(ok());
  rig.notifier->on_session_changed();
  CHECK(rig.connection.posts.size() == 2);
  rig.stats.week = R"({"state":"2"})";
  rig.notifier->on_session_changed();
  REQUIRE(rig.connection.posts.size() == 3);
  CHECK(rig.connection.posts[2].path == "/api/states/sensor.workout_week");
  rig.answer_posts(std::unexpected(shared::Error::network_unreachable), 2);
  rig.notifier->on_session_changed();  // the failed one goes again
  CHECK(rig.connection.posts.size() == 4);
}

TEST_CASE("ha_notifier: no last session posts the week alone") {
  Rig rig;
  rig.stats.last_session.reset();
  rig.connect();
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].path == "/api/states/sensor.workout_week");
}

TEST_CASE("ha_notifier: a 403 on the stats refuses them for the run") {
  Rig rig;
  rig.connect();
  CHECK_FALSE(rig.notifier->is_stats_refused());
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  CHECK(rig.notifier->is_stats_refused());
  CHECK(rig.refused_count == 1);
  rig.stats.week = R"({"state":"2"})";
  rig.notifier->on_session_changed();
  rig.connect();
  CHECK(rig.connection.posts.size() == 2);
  // The notices still go.
  rig.remind();
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notifier: an answer after the notifier is freed does nothing") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.remind();
  rig.notifier.reset();
  rig.answer_posts(ok());
  CHECK_FALSE(rig.store.read_string("day_reminder").has_value());
}
