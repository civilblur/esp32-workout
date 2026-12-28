// reminder::HaStatsSender (reminder/service/ha_stats_sender.h): the stats sensors with their refusal (REQUIREMENTS T7).
#include "reminder/service/ha_stats_sender.h"

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "fakes/fake_ha_connection.h"
#include "fakes/memory_kv_store.h"

using home_assistant::HaStatus;

namespace {

constexpr const char* kLastBody = R"({"state":"2026-12-24T09:41:00+01:00"})";
constexpr const char* kWeekBody = R"({"state":"1"})";

std::vector<uint8_t> ok() { return {}; }

// The device: NVS `ha_notify` kept across a restart (a new sender on the same store).
struct Rig {
  FakeHaConnection connection;
  MemoryKvStore store;
  std::unique_ptr<reminder::HaStatsSender> notifier;
  history::HaStats stats{kLastBody, kWeekBody};
  int32_t refused_count = 0;
  std::vector<std::string> log;
  home_assistant::HaLogin login{.ha_url = "http://homeassistant.local:8123", .username = "planted_owner_name"};

  Rig() { boot(); }

  void boot() {
    notifier = std::make_unique<reminder::HaStatsSender>(connection, store, [this] { return login; });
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
};

}  // namespace

TEST_CASE("ha_stats_sender: the stats go on every connect, one after the other, with the bodies made then") {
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

TEST_CASE("ha_stats_sender: a change while a stats post is on its way goes after its answer") {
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

TEST_CASE("ha_stats_sender: a store change posts only the stats that changed, and none while not connected") {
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

TEST_CASE("ha_stats_sender: no last session posts the week alone") {
  Rig rig;
  rig.stats.last_session.reset();
  rig.connect();
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].path == "/api/states/sensor.workout_week");
}

TEST_CASE("ha_stats_sender: a 403 on the stats refuses them for the run") {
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
}

TEST_CASE("ha_stats_sender: a new login clears the stats refusal") {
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

TEST_CASE("ha_stats_sender: the stats refusal is kept across a restart for the same login") {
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
}

TEST_CASE("ha_stats_sender: a kept stats refusal is only its own login's") {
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

TEST_CASE("ha_stats_sender: log out clears the kept stats refusal") {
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

TEST_CASE("ha_stats_sender: the kept stats refusal holds no URL or user name, and nothing logs them") {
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

TEST_CASE("ha_stats_sender: without a saved login the stats refusal lasts the run only") {
  Rig rig;
  rig.login = {};
  rig.connect();
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  CHECK(rig.notifier->is_stats_refused());
  CHECK_FALSE(rig.store.read_string(reminder::kStatsRefusedKey).has_value());
  rig.boot();
  CHECK_FALSE(rig.notifier->is_stats_refused());
}


TEST_CASE("ha_stats_sender: an answer after the sender is freed does nothing") {
  Rig rig;
  rig.connect();
  rig.notifier.reset();
  rig.answer_posts(std::unexpected(shared::Error::forbidden));
  CHECK(rig.refused_count == 0);
  CHECK_FALSE(rig.store.read_string(reminder::kStatsRefusedKey).has_value());
}
