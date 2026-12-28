// Copied from esp32-music-display tests/host/trigger/trigger_service_test.cpp at 63816ace; changed: only the setup; the cases are this firmware's (many trigger records, auto workout music)
#include "trigger/service/trigger_service.h"

#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"
#include "journal/model/record.h"

namespace {

struct TriggerFixture {
  TriggerFixture() { connection.status = home_assistant::HaStatus::connected; }

  FakeHaConnection connection;
  MemoryKvStore store;
  FakeScheduler scheduler;
  trigger::TriggerService service{connection, store, scheduler};
  std::vector<shared::Result<void>> results;

  void run(std::string entity_id) {
    service.run({.label = "Music", .entity_id = std::move(entity_id)},
                [this](shared::Result<void> result) { results.push_back(result); });
  }
};

journal::RecordId make_id(uint8_t last) {
  journal::RecordId id;
  id.bytes.back() = last;
  return id;
}

history::TrainingState make_music_state() {
  history::TrainingState state;
  journal::Record record;
  record.id = make_id(1);
  record.kind = journal::RecordKind::trigger;
  record.changed_at_ms = 1000;
  record.data = trigger::encode_trigger(
      {.id = record.id, .label = "Music", .entity_id = "script.workout_playlist", .is_workout_music = true});
  state.triggers.push_back(std::move(record));
  return state;
}

home_assistant::HaSettings make_settings(bool is_auto) {
  home_assistant::HaSettings settings;
  settings.auto_workout_music = is_auto;
  return settings;
}

}  // namespace

TEST_CASE("trigger service runs a button's entity and reports done") {
  TriggerFixture f;
  f.run("scene.x");
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(f.connection.calls[0].domain == "scene");
  CHECK(f.connection.calls[0].service == "turn_on");
  CHECK(f.connection.calls[0].entity_id == "scene.x");
  CHECK(f.results.empty());  // no optimistic "done"
  f.connection.answer_call({});
  REQUIRE(f.results.size() == 1);
  CHECK(f.results[0].has_value());
  f.scheduler.advance_ms(trigger::kTriggerAnswerMs);
  CHECK(f.results.size() == 1);
}

TEST_CASE("trigger service: an entity that is no action is unsupported, nothing sent") {
  TriggerFixture f;
  f.run("light.x");
  CHECK(f.connection.calls.empty());
  REQUIRE(f.results.size() == 1);
  CHECK(f.results[0].error() == shared::Error::unsupported);
}

TEST_CASE("trigger fails offline") {
  for (const auto status : {home_assistant::HaStatus::logged_out, home_assistant::HaStatus::connecting,
                            home_assistant::HaStatus::unreachable}) {
    TriggerFixture f;
    f.connection.status = status;
    f.run("script.x");
    CHECK(f.connection.calls.empty());
    REQUIRE(f.results.size() == 1);
    CHECK(f.results[0].error() == shared::Error::network_unreachable);
  }
}

TEST_CASE("trigger service: Home Assistant's error answer is remote_rejected") {
  TriggerFixture f;
  f.run("script.x");
  f.connection.answer_call(std::unexpected(shared::Error::remote_rejected));
  REQUIRE(f.results.size() == 1);
  CHECK(f.results[0].error() == shared::Error::remote_rejected);
}

TEST_CASE("trigger service: no answer within 10 s is timed_out, a late answer is ignored") {
  TriggerFixture f;
  f.run("script.x");
  f.scheduler.advance_ms(9999);
  CHECK(f.results.empty());
  f.scheduler.advance_ms(1);
  REQUIRE(f.results.size() == 1);
  CHECK(f.results[0].error() == shared::Error::timed_out);  // connected, no answer: not "can't reach"
  f.connection.answer_call({});
  CHECK(f.results.size() == 1);
}

TEST_CASE("auto workout music once per session") {
  TriggerFixture f;
  const history::TrainingState state = make_music_state();
  f.service.run_auto_workout_music(make_id(7), make_settings(true), state);
  f.service.run_auto_workout_music(make_id(7), make_settings(true), state);
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(f.connection.calls[0].entity_id == "script.workout_playlist");
  trigger::TriggerService restarted{f.connection, f.store, f.scheduler};  // a reboot mid-session
  restarted.run_auto_workout_music(make_id(7), make_settings(true), state);
  CHECK(f.connection.calls.size() == 1);
  restarted.run_auto_workout_music(make_id(8), make_settings(true), state);  // the next session
  CHECK(f.connection.calls.size() == 2);
}

TEST_CASE("auto workout music: nothing when off in settings or no button is the workout music") {
  TriggerFixture f;
  f.service.run_auto_workout_music(make_id(7), make_settings(false), make_music_state());
  f.service.run_auto_workout_music(make_id(7), make_settings(true), history::TrainingState{});
  CHECK(f.connection.calls.empty());
  CHECK(f.store.get_write_count() == 0);
}

TEST_CASE("auto workout music: Home Assistant not connected fails at once, not run later") {
  TriggerFixture f;
  f.connection.status = home_assistant::HaStatus::unreachable;
  const history::TrainingState state = make_music_state();
  std::vector<std::string> sent;
  std::vector<shared::Result<void>> answers;
  const auto on_sent = [&sent](const trigger::TriggerButton& button) { sent.push_back(button.label); };
  const auto on_done = [&answers](const trigger::TriggerButton&, shared::Result<void> result) {
    answers.push_back(result);
  };
  f.service.run_auto_workout_music(make_id(7), make_settings(true), state, on_sent, on_done);
  CHECK(sent == std::vector<std::string>{"Music"});  // the bar shows it as a tap (R44)
  REQUIRE(answers.size() == 1);
  CHECK(answers[0].error() == shared::Error::network_unreachable);
  f.connection.set_status(home_assistant::HaStatus::connected);
  f.scheduler.advance_ms(60'000);
  f.service.run_auto_workout_music(make_id(7), make_settings(true), state, on_sent, on_done);
  CHECK(f.connection.calls.empty());  // once per session id, also when it failed
  CHECK(sent.size() == 1);
}

TEST_CASE("auto workout music: the answer reaches on_done") {
  TriggerFixture f;
  std::vector<shared::Result<void>> answers;
  f.service.run_auto_workout_music(make_id(7), make_settings(true), make_music_state(), {},
                                   [&answers](const trigger::TriggerButton& button, shared::Result<void> result) {
                                     CHECK(button.entity_id == "script.workout_playlist");
                                     answers.push_back(result);
                                   });
  REQUIRE(f.connection.calls.size() == 1);
  CHECK(answers.empty());  // nothing done before the answer
  f.connection.answer_call({});
  REQUIRE(answers.size() == 1);
  CHECK(answers[0].has_value());
}

namespace {

// A store whose every write fails (a full or broken NVS).
class RefusingKvStore final : public shared::KvStore {
 public:
  shared::Result<std::string> read_string(std::string_view) const override {
    return std::unexpected(shared::Error::not_found);
  }
  shared::Result<void> write_string(std::string_view, std::string_view) override {
    ++write_count;
    return std::unexpected(shared::Error::storage_failed);
  }
  shared::Result<void> erase_key(std::string_view) override { return {}; }
  shared::Result<void> erase_all_keys() override { return {}; }
  bool is_empty() const override { return true; }
  int write_count = 0;
};

}  // namespace

TEST_CASE("auto workout music: the session not stored, nothing sent") {
  TriggerFixture f;
  RefusingKvStore refusing;
  trigger::TriggerService service{f.connection, refusing, f.scheduler};
  service.run_auto_workout_music(make_id(7), make_settings(true), make_music_state());
  CHECK(refusing.write_count == 1);  // stored before the call: the call waits for the write
  CHECK(f.connection.calls.empty());
}
