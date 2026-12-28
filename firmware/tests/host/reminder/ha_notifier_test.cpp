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
  home_assistant::HaLogin login{.ha_url = "http://homeassistant.local:8123", .username = "planted_owner_name"};

  Rig() { boot(); }

  void boot() {
    notifier = std::make_unique<reminder::HaNotifier>(connection, store, clock, [this] { return login; });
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

TEST_CASE("ha_notifier: the stats go on every connect, one after the other, with the bodies made then") {
  Rig rig;
  rig.connect();
  REQUIRE(rig.connection.posts.size() == 1);  // the week waits for the last session's answer
  CHECK(rig.connection.posts[0].path == "/api/states/sensor.workout_last_session");
  CHECK(rig.connection.posts[0].json_body == kLastBody);
  CHECK(rig.connection.posts[0].log_path.empty());  // the device's own sensor ids: logged as they are
  rig.answer_posts(ok());
  REQUIRE(rig.connection.posts.size() == 2);
  CHECK(rig.connection.posts[1].path == "/api/states/sensor.workout_week");
  CHECK(rig.connection.posts[1].json_body == kWeekBody);
  rig.connect();  // again after a drop: sent again though unchanged
  rig.answer_posts(ok(), 2);
  CHECK(rig.connection.posts.size() == 4);
}

TEST_CASE("ha_notifier: a change while a stats post is on its way goes after its answer") {
  Rig rig;
  rig.connect();
  rig.stats.last_session = R"({"state":"2026-12-24T10:00:00+01:00"})";
  rig.notifier->on_session_changed();
  CHECK(rig.connection.posts.size() == 1);  // one stats post at a time
  rig.answer_posts(ok());
  REQUIRE(rig.connection.posts.size() == 3);
  CHECK(rig.connection.posts[1].json_body == R"({"state":"2026-12-24T10:00:00+01:00"})");
  CHECK(rig.connection.posts[2].path == "/api/states/sensor.workout_week");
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
  // The week was never tried: one refused post, not two (Home Assistant counts each 401 as a failed login).
  CHECK(rig.connection.posts.size() == 1);
  rig.stats.week = R"({"state":"2"})";
  rig.notifier->on_session_changed();
  rig.connect();
  CHECK(rig.connection.posts.size() == 1);
  // The notices still go.
  rig.remind();
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notifier: a new login clears the stats refusal") {
  Rig rig;
  rig.connect();
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  REQUIRE(rig.notifier->is_stats_refused());
  rig.connection.status = HaStatus::logged_out;
  rig.notifier->on_logged_out();
  CHECK_FALSE(rig.notifier->is_stats_refused());
  rig.connect();  // another user, an administrator
  rig.answer_posts(ok(), 1);
  CHECK(rig.connection.posts.size() == 3);
  CHECK_FALSE(rig.notifier->is_stats_refused());
}

TEST_CASE("ha_notifier: the stats refusal is kept across a restart for the same login") {
  Rig rig;
  rig.connect();
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  REQUIRE(rig.notifier->is_stats_refused());
  rig.boot();  // a restart: no 401 again at the connect (Home Assistant's ban counter)
  CHECK(rig.notifier->is_stats_refused());
  rig.connect();
  rig.notifier->on_session_changed();
  CHECK(rig.connection.posts.size() == 1);
  CHECK(rig.refused_count == 1);
  rig.remind();  // the notices still go
  CHECK(rig.count_posts(kPhonePath) == 1);
}

TEST_CASE("ha_notifier: a kept stats refusal is only its own login's") {
  for (const bool is_other_url : {false, true}) {
    CAPTURE(is_other_url);
    Rig rig;
    rig.connect();
    rig.answer_posts(std::unexpected(shared::Error::forbidden));
    if (is_other_url) {
      rig.login.ha_url = "http://192.168.1.20:8123";
    } else {
      rig.login.username = "admin";
    }
    rig.boot();
    CHECK_FALSE(rig.notifier->is_stats_refused());
    rig.connect();
    CHECK(rig.connection.posts.size() == 2);  // the last session posted again
  }
}

TEST_CASE("ha_notifier: log out clears the kept stats refusal") {
  Rig rig;
  rig.connect();
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  REQUIRE(rig.store.read_string(reminder::kStatsRefusedKey).has_value());
  rig.connection.status = HaStatus::logged_out;
  rig.notifier->on_logged_out();
  CHECK_FALSE(rig.store.read_string(reminder::kStatsRefusedKey).has_value());
  rig.boot();  // the same user logs in again, made an administrator meanwhile
  CHECK_FALSE(rig.notifier->is_stats_refused());
  rig.connect();
  CHECK(rig.connection.posts.size() == 2);
}

TEST_CASE("ha_notifier: the kept stats refusal holds no URL or user name, and nothing logs them") {
  Rig rig;
  rig.connect();
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  const shared::Result<std::string> kept = rig.store.read_string(reminder::kStatsRefusedKey);
  REQUIRE(kept.has_value());
  CHECK(kept->size() == 16);
  CHECK(kept->find("planted_owner_name") == std::string::npos);
  CHECK(kept->find("homeassistant") == std::string::npos);
  rig.notifier->on_logged_out();
  for (const std::string& line : rig.log) {
    CHECK(line.find("planted_owner_name") == std::string::npos);
    CHECK(line.find("homeassistant") == std::string::npos);
  }
}

TEST_CASE("ha_notifier: without a saved login the stats refusal lasts the run only") {
  Rig rig;
  rig.login = {};
  rig.connect();
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  CHECK(rig.notifier->is_stats_refused());
  CHECK_FALSE(rig.store.read_string(reminder::kStatsRefusedKey).has_value());
  rig.boot();
  CHECK_FALSE(rig.notifier->is_stats_refused());
}

TEST_CASE("ha_notifier: a forbidden notify post does not refuse the stats") {
  Rig rig;
  rig.connect();
  rig.answer_posts(ok());
  rig.remind();
  rig.answer_posts(std::unexpected(shared::Error::forbidden), 2);
  CHECK_FALSE(rig.notifier->is_stats_refused());
  CHECK(rig.refused_count == 0);
  rig.stats.week = R"({"state":"2"})";
  rig.notifier->on_session_changed();
  CHECK(rig.connection.posts.size() == 4);
}

TEST_CASE("ha_notifier: a rejected notify backs off 1, 2, 4 … 60 minutes; an answer resets it") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.notifier->make_stats = {};
  rig.remind();
  for (const int64_t gap_min : {1, 2, 4, 8, 16, 32, 60, 60}) {
    rig.answer_posts(std::unexpected(shared::Error::remote_rejected), rig.connection.posts.size() - 1);
    const size_t sent = rig.connection.posts.size();
    rig.clock.uptime_ms += gap_min * 60'000 - 1;
    rig.remind();
    CHECK(rig.connection.posts.size() == sent);
    rig.clock.uptime_ms += 1;
    rig.remind();
    CHECK(rig.connection.posts.size() == sent + 1);
  }
  rig.answer_posts(ok(), rig.connection.posts.size() - 1);
  // The next day's first failure waits a minute again.
  rig.remind(kNextDay);
  rig.answer_posts(std::unexpected(shared::Error::remote_rejected), rig.connection.posts.size() - 1);
  const size_t sent = rig.connection.posts.size();
  rig.clock.uptime_ms += 60'000;
  rig.remind(kNextDay);
  CHECK(rig.connection.posts.size() == sent + 1);
}

TEST_CASE("ha_notifier: an answer after the notifier is freed does nothing") {
  Rig rig;
  rig.connection.status = HaStatus::connected;
  rig.remind();
  rig.notifier.reset();
  rig.answer_posts(ok());
  CHECK_FALSE(rig.store.read_string("day_reminder").has_value());
}
