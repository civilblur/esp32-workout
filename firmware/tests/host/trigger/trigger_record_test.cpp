#include "trigger/model/trigger_record.h"

#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "history/service/training_store.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "record_test_support.h"

using trigger::TriggerButton;

namespace {

journal::RecordId make_id(char digit) { return *journal::RecordId::parse_hex(std::string(32, digit)); }

journal::Record make_trigger(char id, const std::string& label, int32_t order, bool is_workout_music,
                             int64_t changed_at_ms = 1000, bool is_hidden = false) {
  journal::Record record;
  record.id = make_id(id);
  record.kind = journal::RecordKind::trigger;
  record.changed_at_ms = changed_at_ms;
  record.is_hidden = is_hidden;
  record.data = trigger::encode_trigger({.label = label,
                                         .entity_id = "script." + std::string(1, id),
                                         .order = order,
                                         .is_workout_music = is_workout_music});
  return record;
}

history::TrainingState make_state(std::vector<journal::Record> triggers) {
  history::TrainingState state;
  state.triggers = std::move(triggers);
  return state;
}

std::vector<std::string> get_labels(const history::TrainingState& state) {
  std::vector<std::string> labels;
  for (const TriggerButton& button : trigger::make_trigger_list(state)) labels.push_back(button.label);
  return labels;
}

struct Device {
  Device() {
    REQUIRE(journal.open([] { return make_id('d'); }, [](const journal::Record&) {}).has_value());
    store.finish_load();
  }

  demo::MemoryJournalFiles files;
  FakeScheduler scheduler;
  journal::Journal journal{files, false};
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};
};

}  // namespace

TEST_CASE("trigger_record.reads_the_fixture") {
  const journal::Record record = test_support::read_fixture("trigger");
  const auto button = trigger::parse_trigger(record);
  REQUIRE(button.has_value());
  CHECK(button->id == record.id);
  CHECK(button->label == "Workout music");
  CHECK(button->entity_id == "script.workout_music");
  CHECK(button->order == 0);
  CHECK(button->is_workout_music);
}

TEST_CASE("trigger_record.round_trip_keeps_unknown_keys") {
  test_support::check_round_trip(journal::RecordKind::trigger, trigger::parse_trigger, trigger::encode_trigger);
}

TEST_CASE("trigger_record.a_failed_allocation_gives_an_empty_encode") {
  const auto button = trigger::parse_trigger(test_support::read_fixture("trigger"));
  REQUIRE(button.has_value());
  test_support::check_no_partial_encode([&] { return trigger::encode_trigger(*button); });
}

TEST_CASE("trigger_record.refuses_another_kind_and_a_button_without_an_entity") {
  const journal::Record record = test_support::read_fixture("trigger");
  CHECK_FALSE(trigger::parse_trigger(test_support::read_fixture("settings")).has_value());
  for (const char* data : {"{}", R"({"label":"a"})", R"({"label":"a","entity_id":""})",
                           R"({"entity_id":"script.a"})"}) {
    CAPTURE(data);
    CHECK_FALSE(trigger::parse_trigger(test_support::with_data(record, data)).has_value());
  }
}

TEST_CASE("trigger_record.the list goes by order, then label") {
  const auto state = make_state({make_trigger('a', "Last", 3, false), make_trigger('b', "Beta", 2, false),
                                 make_trigger('c', "Alpha", 2, false), make_trigger('d', "Zed", 1, false)});
  CHECK(get_labels(state) == std::vector<std::string>{"Zed", "Alpha", "Beta", "Last"});
}

TEST_CASE("trigger_record.a hidden trigger leaves the list") {
  const auto state =
      make_state({make_trigger('a', "Kept", 0, false), make_trigger('b', "Gone", 1, true, 2000, true)});
  CHECK(get_labels(state) == std::vector<std::string>{"Kept"});
  CHECK_FALSE(trigger::find_workout_music(state).has_value());
}

TEST_CASE("trigger_record.latest workout music wins") {
  const auto state = make_state({make_trigger('a', "Newer", 0, true, 3000), make_trigger('b', "Older", 1, true, 2000),
                                 make_trigger('c', "Not music", 2, false, 4000)});
  const auto music = trigger::find_workout_music(state);
  REQUIRE(music.has_value());
  CHECK(music->label == "Newer");
}

TEST_CASE("trigger_record.the store keeps the newest version of every trigger") {
  Device device;
  device.store.apply(make_trigger('a', "First", 0, false, 1000));
  device.store.apply(make_trigger('b', "Other", 1, false, 1000));
  device.store.apply(make_trigger('a', "Renamed", 0, false, 3000));
  device.store.apply(make_trigger('a', "Stale", 0, false, 2000));
  CHECK(get_labels(device.store.get_state()) == std::vector<std::string>{"Renamed", "Other"});
  device.store.apply(make_trigger('b', "Other", 1, false, 4000, true));
  CHECK(device.store.get_state().triggers.size() == 2);  // the hidden one is kept
  CHECK(get_labels(device.store.get_state()) == std::vector<std::string>{"Renamed"});
  CHECK(device.store.get_ignored_count() == 0);
}

TEST_CASE("trigger_record.the store keeps the newest ha_settings, seeded or pulled") {
  Device device;
  history::load_seeds(device.store);
  REQUIRE(device.store.get_state().ha_settings.has_value());
  CHECK(device.store.get_state().ha_settings->changed_at_ms == 0);

  journal::Record pulled = test_support::read_fixture("ha_settings");
  journal::Record button = test_support::read_fixture("trigger");
  pulled.seq = button.seq = 0;  // as the server sends them
  std::optional<int32_t> written;
  device.store.store_pulled({pulled, button},
                            [&](shared::Result<int32_t> result) { written = result.value_or(-1); });
  device.scheduler.run_due();
  CHECK(written == 2);
  CHECK(device.store.get_state().ha_settings->data == pulled.data);
  CHECK(device.store.get_state().triggers.size() == 1);

  journal::Record older = pulled;  // another id, changed before the kept one
  older.id = make_id('e');
  older.changed_at_ms -= 1;
  older.data = "{}";
  device.store.apply(older);
  CHECK(device.store.get_state().ha_settings->data == pulled.data);
  CHECK(device.store.get_ignored_count() == 0);
}
