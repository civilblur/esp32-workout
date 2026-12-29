// app::HaSettingsController (app/service/ha_settings_controller.h): the ha_settings and trigger records behind the
// pages, the screen's choices and the media player handed on at every store change, and the one-time move of plan
// 6b's choices out of NVS `display` (ruling R27), over a real journal and training store on memory files.
#include "app/service/ha_settings_controller.h"

#include <doctest/doctest.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"
#include "history/service/load_training.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"

using home_assistant::EntityOption;
using home_assistant::HaSettings;
using trigger::TriggerButton;

namespace {

constexpr int64_t kNowMs = 1'798'200'000'000;  // 2026-12-25

journal::WriterId make_writer_id() { return *journal::RecordId::parse_hex(std::string(32, 'd')); }
journal::WriterId make_web_writer_id() { return *journal::RecordId::parse_hex(std::string(32, 'e')); }
journal::RecordId make_settings_id() { return *journal::RecordId::parse_hex(home_assistant::kHaSettingsId); }

EntityOption make_option(const char* entity_id, const char* name) {
  return {.entity_id = entity_id, .name = name, .state = {}};
}

std::string get_id(const std::optional<EntityOption>& option) {
  return option ? std::string(option->entity_id) : std::string("none");
}

// NVS `display` as the controller gets it: the memory store, with a key's next writes or its reads failing.
class FlakyKvStore final : public shared::KvStore {
 public:
  explicit FlakyKvStore(MemoryKvStore& store) : store_(store) {}
  shared::Result<std::string> read_string(std::string_view key) const override {
    if (key == unreadable_key) return std::unexpected(shared::Error::storage_failed);
    return store_.read_string(key);
  }
  shared::Result<void> write_string(std::string_view key, std::string_view value) override {
    if (key == failing_key && failing_count > 0) {
      --failing_count;
      return std::unexpected(shared::Error::storage_failed);
    }
    return store_.write_string(key, value);
  }
  shared::Result<void> erase_key(std::string_view key) override { return store_.erase_key(key); }
  shared::Result<void> erase_all_keys() override { return store_.erase_all_keys(); }

  std::string failing_key;  // its next failing_count writes fail
  int32_t failing_count = 0;
  std::string unreadable_key;  // every read of it fails (storage_failed)

 private:
  MemoryKvStore& store_;
};

// The device: a journal on memory files and NVS `display`, both kept across a restart (boot).
struct Rig {
  demo::MemoryJournalFiles files;
  MemoryKvStore display;
  FlakyKvStore display_port{display};
  FakeScheduler scheduler;
  std::unique_ptr<journal::Journal> journal;
  std::unique_ptr<journal::InlineJournalWriter> writer;
  std::unique_ptr<history::TrainingStore> training;
  std::unique_ptr<app::HaSettingsController> controller;
  std::vector<display::HaChoices> watched;          // each set_watched
  std::vector<home_assistant::MediaWatch> players;  // each set_media
  int32_t change_count = 0;                          // store changes since the boot
  int64_t now_ms = kNowMs;

  Rig() { boot(); }

  // A start: the journal read again from its files.
  void boot() {
    settle();
    controller.reset();
    training.reset();
    writer.reset();
    journal.reset();
    journal = std::make_unique<journal::Journal>(files, false);
    writer = std::make_unique<journal::InlineJournalWriter>(*journal, scheduler);
    training = std::make_unique<history::TrainingStore>(*writer);
    REQUIRE(history::load_training(*journal, *training, make_writer_id));
    change_count = 0;
    watched.clear();
    players.clear();
    // As AppController: every store change goes to refresh.
    training->on_changed = [this] {
      ++change_count;
      if (controller) controller->refresh();
    };
    controller = std::make_unique<app::HaSettingsController>(app::HaSettingsPorts{
        .training = *training,
        .scheduler = scheduler,
        .record_time = [this] { return journal::RecordTime{.unix_ms = now_ms += 1000, .is_approximate = false}; },
        .display_store = display_port,
        .set_watched = [this](const display::HaChoices& choices) { watched.push_back(choices); },
        .set_media = [this](const home_assistant::MediaWatch& watch) { players.push_back(watch); },
        .log = {}});
  }

  void start() {
    controller->start();
    settle();
  }

  void settle() {
    for (int i = 0; i < 20; ++i) scheduler.advance_ms(100);
  }

  HaSettings get_record_settings() const { return home_assistant::read_ha_settings(training->get_state().ha_settings); }

  // The owner's picks as plan 6b stored them on the board.
  void store_owner_picks() {
    REQUIRE(display.write_string("presence_entity", "binary_sensor.x"));
    REQUIRE(display.write_string("presence_name", "Hall"));
    REQUIRE(display.write_string("rel_light", "light.y"));
    REQUIRE(display.write_string("rel_light_name", "Desk"));
    REQUIRE(display.write_string("rel_strongest", "55"));
  }

  // Saves an ha_settings version straight through the store (as an earlier page or the web did).
  void save_settings_data(std::string data) {
    std::optional<shared::Result<void>> saved;
    training->save({journal::make_own_record(make_settings_id(), journal::RecordKind::ha_settings,
                                             {.unix_ms = now_ms += 1000, .is_approximate = false}, false,
                                             std::move(data))},
                   [&saved](shared::Result<void> result) { saved = result; });
    settle();
    REQUIRE(saved.has_value());
    REQUIRE(saved->has_value());
  }

  std::vector<std::string> get_labels() const {
    std::vector<std::string> labels;
    for (const TriggerButton& button : controller->get_triggers()) labels.push_back(button.label);
    return labels;
  }

  std::optional<TriggerButton> find_trigger(const std::string& label) const {
    for (const journal::Record& record : training->get_state().triggers) {
      auto button = trigger::parse_trigger(record);
      if (button && button->label == label) return *button;
    }
    return std::nullopt;
  }

  shared::Result<void> save_trigger(TriggerButton button) {
    std::optional<shared::Result<void>> saved;
    controller->save_trigger(std::move(button), [&saved](shared::Result<void> result) { saved = result; });
    settle();
    REQUIRE(saved.has_value());
    return *saved;
  }
};

void check_owner_picks(const display::HaChoices& choices) {
  REQUIRE(choices.presence);
  CHECK(choices.presence->entity_id == "binary_sensor.x");
  CHECK(choices.presence->name == "Hall");
  REQUIRE(choices.light);
  CHECK(choices.light->entity_id == "light.y");
  CHECK(choices.light->name == "Desk");
  CHECK(choices.reference_max_pct == 55);
}

}  // namespace

// ---- The plan's three ----

TEST_CASE("ha_settings_controller: picking a media player writes one version with it and keeps the other fields") {
  Rig rig;
  rig.save_settings_data(
      R"({"media_player":null,"presence_sensor":{"entity_id":"binary_sensor.hall","name":"Hall"},)"
      R"("reference_light":{"entity_id":"light.desk","name":"Desk"},"reference_max_pct":40,)"
      R"("notify_action":"notify.mobile_app_phone","auto_workout_music":true,"web_only":7})");
  rig.boot();
  rig.start();
  REQUIRE_FALSE(rig.players.empty());
  CHECK(rig.players.back() == home_assistant::MediaWatch{});

  std::optional<shared::Result<void>> saved;
  rig.controller->change_settings(
      [](HaSettings& settings) { settings.media_player = make_option("media_player.kitchen", "Kitchen"); },
      [&saved](shared::Result<void> result) { saved = result; });
  rig.settle();

  REQUIRE(saved.has_value());
  CHECK(saved->has_value());
  CHECK(rig.change_count == 1);  // one version
  const journal::Record& record = *rig.training->get_state().ha_settings;
  CHECK(record.id == make_settings_id());
  const HaSettings settings = rig.get_record_settings();
  CHECK(get_id(settings.media_player) == "media_player.kitchen");
  CHECK(get_id(settings.presence_sensor) == "binary_sensor.hall");
  CHECK(get_id(settings.reference_light) == "light.desk");
  CHECK(settings.reference_max_pct == 40);
  CHECK(settings.notify_action == std::optional<std::string>("notify.mobile_app_phone"));
  CHECK(settings.auto_workout_music);
  CHECK(record.data.find("\"web_only\":7") != std::string::npos);  // the unknown key kept
  REQUIRE_FALSE(rig.players.empty());
  CHECK(rig.players.back().media ==
        home_assistant::MediaEntityIds{.player = "media_player.kitchen",
                                       .control = "media_player.kitchen",
                                       .volume = "media_player.kitchen",
                                       .level = "media_player.kitchen"});
  CHECK(rig.players.back().speakers.empty());  // the rest alarm is not Speaker
}

TEST_CASE("ha_settings_controller: the media watch routes each entity, and the Alarm speaker only with Speaker") {
  Rig rig;
  rig.save_settings_data(
      R"({"media_player":{"entity_id":"media_player.lr","name":"Living room"},)"
      R"("media_control":{"entity_id":"media_player.group","name":"Group"},)"
      R"("media_volume":{"entity_id":"media_player.amp","name":"Amp"},"ha_rest_alarm":"notify",)"
      R"("rest_alarm_speaker":{"entity_id":"media_player.kitchen","name":"Kitchen"}})");
  rig.boot();
  rig.start();
  REQUIRE_FALSE(rig.players.empty());
  CHECK(rig.players.back().media == home_assistant::MediaEntityIds{.player = "media_player.lr",
                                                                    .control = "media_player.group",
                                                                    .volume = "media_player.amp",
                                                                    .level = "media_player.amp"});
  CHECK(rig.players.back().speakers.empty());
  rig.controller->change_settings([](HaSettings& settings) { settings.ha_rest_alarm = home_assistant::HaRestAlarm::speaker; });
  rig.settle();
  CHECK(rig.players.back().speakers == std::vector<std::string>{"media_player.kitchen"});  // the older single key
  rig.controller->change_settings([](HaSettings& settings) {
    settings.rest_alarm_speakers.push_back({.entity_id = "media_player.bedroom", .name = "Bedroom"});
  });
  rig.settle();
  CHECK(rig.players.back().speakers == std::vector<std::string>{"media_player.kitchen", "media_player.bedroom"});
  rig.controller->change_settings([](HaSettings& settings) { settings.rest_alarm_speakers.clear(); });
  rig.settle();
  CHECK(rig.players.back().speakers == std::vector<std::string>{"media_player.lr"});  // none: the media player
}

TEST_CASE("ha_settings_controller: a pulled ha_settings with another reference light goes to set_watched") {
  Rig rig;
  rig.start();
  REQUIRE_FALSE(rig.watched.empty());
  CHECK_FALSE(rig.watched.back().light);

  journal::Record pulled;
  pulled.id = make_settings_id();
  pulled.kind = journal::RecordKind::ha_settings;
  pulled.kind_name = "ha_settings";
  pulled.changed_at_ms = kNowMs + 60'000;
  pulled.writer = make_web_writer_id();
  pulled.data = R"({"reference_light":{"entity_id":"light.z","name":"Lamp"},"reference_max_pct":35})";
  std::optional<shared::Result<int32_t>> stored;
  rig.training->store_pulled({pulled}, [&stored](shared::Result<int32_t> result) { stored = result; });
  rig.settle();

  REQUIRE(stored.has_value());
  CHECK(stored->value_or(0) == 1);
  REQUIRE_FALSE(rig.watched.empty());
  REQUIRE(rig.watched.back().light);
  CHECK(rig.watched.back().light->entity_id == "light.z");
  CHECK(rig.watched.back().light->name == "Lamp");
  CHECK(rig.watched.back().reference_max_pct == 35);
}

TEST_CASE("ha_settings_controller: a store change that leaves the choices hands nothing on") {
  Rig rig;
  rig.start();
  const size_t watched_count = rig.watched.size();
  const size_t player_count = rig.players.size();
  CHECK(rig.save_trigger({.label = "Lights", .entity_id = "script.lights"}).has_value());
  CHECK(rig.watched.size() == watched_count);
  CHECK(rig.players.size() == player_count);
}

TEST_CASE("ha_settings_controller: a hidden trigger leaves the list") {
  Rig rig;
  rig.start();
  REQUIRE(rig.save_trigger({.label = "Lights", .entity_id = "script.lights"}).has_value());
  REQUIRE(rig.save_trigger({.label = "Music", .entity_id = "script.music"}).has_value());
  CHECK(rig.get_labels() == std::vector<std::string>{"Lights", "Music"});
  const std::optional<TriggerButton> lights = rig.find_trigger("Lights");
  REQUIRE(lights);

  std::optional<shared::Result<void>> deleted;
  rig.controller->delete_trigger(lights->id, [&deleted](shared::Result<void> result) { deleted = result; });
  rig.settle();

  REQUIRE(deleted.has_value());
  CHECK(deleted->has_value());
  CHECK(rig.get_labels() == std::vector<std::string>{"Music"});
  bool is_hidden = false;
  for (const journal::Record& record : rig.training->get_state().triggers) {
    if (record.id == lights->id) is_hidden = record.is_hidden;
  }
  CHECK(is_hidden);  // a delete is the hidden flag
}

TEST_CASE("ha_settings_controller: deleting a button the store does not hold is not_found") {
  Rig rig;
  rig.start();
  std::optional<shared::Result<void>> deleted;
  rig.controller->delete_trigger(make_web_writer_id(), [&deleted](shared::Result<void> result) { deleted = result; });
  REQUIRE(deleted.has_value());
  CHECK(deleted->error() == shared::Error::not_found);
}

// ---- Trigger buttons ----

TEST_CASE("ha_settings_controller: a new button gets an id and the next place") {
  Rig rig;
  rig.start();
  REQUIRE(rig.save_trigger({.label = "Lights", .entity_id = "script.lights", .order = 7}).has_value());
  REQUIRE(rig.save_trigger({.label = "Music", .entity_id = "script.music"}).has_value());
  const std::optional<TriggerButton> lights = rig.find_trigger("Lights");
  const std::optional<TriggerButton> music = rig.find_trigger("Music");
  REQUIRE(lights);
  REQUIRE(music);
  CHECK(lights->id != journal::RecordId{});
  CHECK(music->id != lights->id);
  CHECK(lights->order == 0);  // the first
  CHECK(music->order == 1);   // the highest + 1

  // An edit keeps its id and place.
  TriggerButton renamed = *lights;
  renamed.label = "Lamps";
  REQUIRE(rig.save_trigger(renamed).has_value());
  CHECK(rig.get_labels() == std::vector<std::string>{"Lamps", "Music"});
  CHECK(rig.find_trigger("Lamps")->id == lights->id);
}

TEST_CASE("ha_settings_controller: marking a second trigger as workout music unmarks the first") {
  Rig rig;
  rig.start();
  REQUIRE(rig.save_trigger({.label = "Plex", .entity_id = "script.plex", .is_workout_music = true}).has_value());
  REQUIRE(rig.save_trigger({.label = "Lights", .entity_id = "script.lights"}).has_value());
  TriggerButton spotify{.label = "Spotify", .entity_id = "script.spotify", .is_workout_music = true};
  const int32_t changes_before = rig.change_count;
  REQUIRE(rig.save_trigger(spotify).has_value());

  CHECK(rig.change_count == changes_before + 1);  // one save
  CHECK_FALSE(rig.find_trigger("Plex")->is_workout_music);
  CHECK(rig.find_trigger("Spotify")->is_workout_music);
  CHECK_FALSE(rig.find_trigger("Lights")->is_workout_music);
  const std::optional<TriggerButton> music = trigger::find_workout_music(rig.training->get_state());
  REQUIRE(music);
  CHECK(music->label == "Spotify");
}

// ---- Writes ----

TEST_CASE("ha_settings_controller: a change while one is saving is saved after it") {
  Rig rig;
  rig.start();
  rig.controller->change_choices([](display::HaChoices& choices) { choices.light = make_option("light.a", "A"); });
  rig.controller->change_choices([](display::HaChoices& choices) { choices.reference_max_pct = 45; });
  REQUIRE_FALSE(rig.watched.empty());
  CHECK(get_id(rig.watched.back().light) == "light.a");  // in use at once
  CHECK(rig.watched.back().reference_max_pct == 45);
  rig.settle();

  const HaSettings settings = rig.get_record_settings();
  CHECK(get_id(settings.reference_light) == "light.a");
  CHECK(settings.reference_max_pct == 45);
  CHECK(get_id(rig.controller->get_choices().light) == "light.a");
}

TEST_CASE("ha_settings_controller: a failed save goes back to the record's choices") {
  Rig rig;
  rig.start();
  rig.files.set_failing(true);
  std::optional<shared::Result<void>> saved;
  rig.controller->change_choices([](display::HaChoices& choices) { choices.light = make_option("light.a", "A"); },
                                 [&saved](shared::Result<void> result) { saved = result; });
  REQUIRE_FALSE(rig.watched.empty());
  CHECK(get_id(rig.watched.back().light) == "light.a");
  rig.settle();

  REQUIRE(saved.has_value());
  CHECK_FALSE(saved->has_value());
  REQUIRE_FALSE(rig.watched.empty());
  CHECK_FALSE(rig.watched.back().light);
  CHECK_FALSE(rig.controller->get_choices().light);
  CHECK_FALSE(rig.get_record_settings().reference_light);
}

// ---- The move (R27) ----

TEST_CASE("ha_settings_controller: the move carries the owner's picks into the record") {
  Rig rig;
  rig.store_owner_picks();
  REQUIRE(rig.display.write_string("brightness_pct", "60"));  // another screen setting
  auto expected_values = rig.display.get_values();
  expected_values["ha_moved"] = "1";
  rig.start();
  CHECK(rig.display.get_values() == expected_values);  // nothing else in NVS touched

  const HaSettings settings = rig.get_record_settings();
  check_owner_picks(app::to_ha_choices(settings));
  CHECK_FALSE(settings.media_player);  // the seed's other fields kept
  CHECK_FALSE(settings.notify_action);
  CHECK(rig.training->get_state().ha_settings->id == make_settings_id());
  REQUIRE_FALSE(rig.watched.empty());
  check_owner_picks(rig.watched.back());
  CHECK(rig.display.read_string("ha_moved").value_or("") == "1");
  CHECK(rig.display.read_string("presence_entity").value_or("") == "binary_sensor.x");  // never erased
  CHECK(rig.display.read_string("rel_light").value_or("") == "light.y");
  CHECK(rig.display.get_erase_count() == 0);

  // A second start writes nothing new and hands the record's picks on.
  const journal::Record moved = *rig.training->get_state().ha_settings;
  rig.boot();
  rig.start();
  CHECK(rig.change_count == 0);
  CHECK(rig.training->get_state().ha_settings->changed_at_ms == moved.changed_at_ms);
  REQUIRE_FALSE(rig.watched.empty());
  check_owner_picks(rig.watched.back());
}

TEST_CASE("ha_settings_controller: the move keeps the record's other fields") {
  Rig rig;
  rig.save_settings_data(
      R"({"media_player":{"entity_id":"media_player.kitchen","name":"Kitchen"},"presence_sensor":null,)"
      R"("reference_light":null,"reference_max_pct":70,"notify_action":"notify.notify","auto_workout_music":true})");
  rig.store_owner_picks();
  rig.boot();
  rig.start();

  const HaSettings settings = rig.get_record_settings();
  check_owner_picks(app::to_ha_choices(settings));
  CHECK(get_id(settings.media_player) == "media_player.kitchen");
  CHECK(settings.notify_action == std::optional<std::string>("notify.notify"));
  CHECK(settings.auto_workout_music);
}

TEST_CASE("ha_settings_controller: with the marker set the record is untouched") {
  Rig rig;
  rig.save_settings_data(R"({"presence_sensor":{"entity_id":"binary_sensor.other","name":"Other"}})");
  rig.store_owner_picks();
  REQUIRE(rig.display.write_string("ha_moved", "1"));
  rig.boot();
  rig.start();

  CHECK(rig.change_count == 0);
  CHECK(get_id(rig.get_record_settings().presence_sensor) == "binary_sensor.other");
  CHECK_FALSE(rig.get_record_settings().reference_light);
  REQUIRE_FALSE(rig.watched.empty());
  CHECK(get_id(rig.watched.back().presence) == "binary_sensor.other");
}

TEST_CASE("ha_settings_controller: nothing to move writes nothing") {
  Rig rig;
  REQUIRE(rig.display.write_string("presence_entity", ""));  // cleared picks: empty ids, no reference max
  REQUIRE(rig.display.write_string("rel_light", ""));
  REQUIRE(rig.display.write_string("brightness_pct", "60"));  // another screen setting
  rig.start();
  CHECK(rig.change_count == 0);
  CHECK_FALSE(rig.display.read_string("ha_moved").has_value());
}

TEST_CASE("ha_settings_controller: a reference max alone is moved") {
  Rig rig;
  REQUIRE(rig.display.write_string("rel_strongest", "55"));
  rig.start();
  CHECK(rig.change_count == 1);
  CHECK(rig.get_record_settings().reference_max_pct == 55);
  CHECK(rig.display.read_string("ha_moved").value_or("") == "1");
}

TEST_CASE("ha_settings_controller: a failed move sets no marker and moves at the next start") {
  Rig rig;
  rig.store_owner_picks();
  rig.files.set_failing(true);
  rig.start();
  CHECK_FALSE(rig.display.read_string("ha_moved").has_value());
  CHECK_FALSE(rig.get_record_settings().presence_sensor);
  CHECK(rig.display.read_string("presence_entity").value_or("") == "binary_sensor.x");
  REQUIRE_FALSE(rig.watched.empty());
  check_owner_picks(rig.watched.back());  // still in use for this run, as before 6c

  rig.files.set_failing(false);
  rig.boot();
  rig.start();
  check_owner_picks(app::to_ha_choices(rig.get_record_settings()));
  CHECK(rig.display.read_string("ha_moved").value_or("") == "1");
}

TEST_CASE("ha_settings_controller: after a failed move the next save carries the picks and sets the marker") {
  Rig rig;
  rig.store_owner_picks();
  rig.files.set_failing(true);
  rig.start();
  rig.files.set_failing(false);

  std::optional<shared::Result<void>> saved;
  rig.controller->change_settings(
      [](HaSettings& settings) { settings.media_player = make_option("media_player.kitchen", "Kitchen"); },
      [&saved](shared::Result<void> result) { saved = result; });
  rig.settle();

  REQUIRE(saved.has_value());
  CHECK(saved->has_value());
  const HaSettings settings = rig.get_record_settings();
  check_owner_picks(app::to_ha_choices(settings));
  CHECK(get_id(settings.media_player) == "media_player.kitchen");
  CHECK(rig.display.read_string("ha_moved").value_or("") == "1");
}

TEST_CASE("ha_settings_controller: a failed marker write never lets a later start overwrite a newer pick") {
  Rig rig;
  rig.store_owner_picks();
  rig.display_port.failing_key = "ha_moved";
  rig.display_port.failing_count = 1;
  rig.start();
  check_owner_picks(app::to_ha_choices(rig.get_record_settings()));  // the move saved, its marker not
  CHECK_FALSE(rig.display.read_string("ha_moved").has_value());

  rig.controller->change_choices([](display::HaChoices& choices) { choices.light = make_option("light.new", "New"); });
  rig.settle();
  CHECK(rig.display.read_string("ha_moved").value_or("") == "1");  // tried again

  rig.boot();
  rig.start();
  CHECK(rig.change_count == 0);
  CHECK(get_id(rig.get_record_settings().reference_light) == "light.new");
  REQUIRE_FALSE(rig.watched.empty());
  CHECK(get_id(rig.watched.back().light) == "light.new");
}

TEST_CASE("ha_settings_controller: a saved move whose marker failed gets only the marker at the next start") {
  Rig rig;
  rig.store_owner_picks();
  rig.display_port.failing_key = "ha_moved";
  rig.display_port.failing_count = 2;
  rig.start();
  const int64_t moved_at_ms = rig.training->get_state().ha_settings->changed_at_ms;
  CHECK_FALSE(rig.display.read_string("ha_moved").has_value());

  rig.boot();
  rig.start();  // the marker fails again: still no new version
  CHECK(rig.change_count == 0);
  CHECK(rig.training->get_state().ha_settings->changed_at_ms == moved_at_ms);
  CHECK_FALSE(rig.display.read_string("ha_moved").has_value());

  rig.boot();
  rig.start();
  CHECK(rig.change_count == 0);
  CHECK(rig.display.read_string("ha_moved").value_or("") == "1");
}

TEST_CASE("ha_settings_controller: an unreadable marker is no missing marker") {
  Rig rig;
  rig.store_owner_picks();
  rig.display_port.unreadable_key = "ha_moved";
  rig.start();
  CHECK(rig.change_count == 0);
  CHECK_FALSE(rig.get_record_settings().presence_sensor);
}

TEST_CASE("ha_settings_controller: a change the store answers busy is saved by the retry") {
  Rig rig;
  rig.start();
  std::optional<shared::Result<void>> other;
  rig.training->save({journal::make_own_record(rig.training->make_record_id(), journal::RecordKind::trigger,
                                               {.unix_ms = rig.now_ms += 1000, .is_approximate = false}, false,
                                               trigger::encode_trigger({.label = "Lights",
                                                                        .entity_id = "script.lights"}))},
                     [&other](shared::Result<void> result) { other = result; });
  REQUIRE(rig.training->is_writing());

  std::optional<shared::Result<void>> saved;
  rig.controller->change_choices([](display::HaChoices& choices) { choices.light = make_option("light.a", "A"); },
                                 [&saved](shared::Result<void> result) { saved = result; });
  rig.scheduler.run_due();  // the other write lands; the change waits kBusyRetryMs
  REQUIRE(other.has_value());
  CHECK(other->has_value());
  CHECK_FALSE(saved.has_value());
  CHECK_FALSE(rig.get_record_settings().reference_light);
  CHECK(get_id(rig.controller->get_choices().light) == "light.a");  // in use meanwhile

  rig.scheduler.advance_ms(app::HaSettingsController::kBusyRetryMs);
  rig.settle();
  REQUIRE(saved.has_value());
  CHECK(saved->has_value());
  CHECK(get_id(rig.get_record_settings().reference_light) == "light.a");
}
