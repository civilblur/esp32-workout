// HaSettingsController: see app/service/ha_settings_controller.h.
#include "app/service/ha_settings_controller.h"

#include <algorithm>
#include <string>
#include <utility>

#include "display/model/display_settings.h"
#include "shared/model/setting.h"

namespace app {
namespace {

using ::home_assistant::EntityOption;
using ::home_assistant::HaSettings;
using ::home_assistant::is_same_entity;

bool is_same_choices(const display::HaChoices& a, const display::HaChoices& b) {
  return is_same_entity(a.presence, b.presence) && is_same_entity(a.light, b.light) &&
         a.reference_max_pct == b.reference_max_pct;
}

std::optional<EntityOption> to_id_and_name(const std::optional<EntityOption>& option) {
  if (!option) return std::nullopt;
  return EntityOption{.entity_id = option->entity_id, .name = option->name, .state = {}};
}

bool has_text(const shared::KvStore& store, std::string_view key) {
  const shared::Result<std::string> text = store.read_string(key);
  return text && !text->empty();
}

journal::RecordId get_settings_id() { return *journal::RecordId::parse_hex(::home_assistant::kHaSettingsId); }

}  // namespace

display::HaChoices to_ha_choices(const HaSettings& settings) {
  return {.presence = to_id_and_name(settings.presence_sensor),
          .light = to_id_and_name(settings.reference_light),
          .reference_max_pct = settings.reference_max_pct};
}

::home_assistant::MediaWatch to_media_watch(const HaSettings& settings) {
  ::home_assistant::MediaWatch watch{.media = ::home_assistant::to_media_entity_ids(settings), .speaker = {}};
  if (settings.ha_rest_alarm == ::home_assistant::HaRestAlarm::speaker) {
    if (const std::optional<EntityOption> speaker = ::home_assistant::get_alarm_speaker(settings)) {
      watch.speaker = std::string(speaker->entity_id);
    }
  }
  return watch;
}

HaSettingsController::HaSettingsController(HaSettingsPorts ports)
    : ports_(std::move(ports)), alive_(std::make_shared<bool>(true)) {}

HaSettingsController::~HaSettingsController() { *alive_ = false; }

void HaSettingsController::log(std::string_view line) const {
  if (ports_.log) ports_.log(line);
}

void HaSettingsController::start() {
  refresh();
  if (is_move_due()) move();
}

void HaSettingsController::refresh() {
  if (is_marker_unsaved_) write_marker();  // the record holds the moved choices: the marker's write is tried again
  const HaSettings settings = get_settings();
  const display::HaChoices choices = to_ha_choices(settings);
  if (!watched_ || !is_same_choices(*watched_, choices)) {
    watched_ = choices;
    if (ports_.set_watched) ports_.set_watched(choices);
  }
  const ::home_assistant::MediaWatch media = to_media_watch(settings);
  if (!media_ || *media_ != media) {
    media_ = media;
    if (ports_.set_media) ports_.set_media(media);
  }
}

HaSettings HaSettingsController::get_settings() const {
  if (pending_) return *pending_;
  return ::home_assistant::read_ha_settings(ports_.training.get_state().ha_settings);
}

void HaSettingsController::change_settings(const std::function<void(HaSettings&)>& change, Done on_done) {
  HaSettings next = get_settings();
  change(next);
  pending_ = std::move(next);
  const uint32_t change_number = ++change_count_;
  refresh();  // in use at once
  // Each try writes the settings as they are then: a later change made while this one waits goes with it.
  save(
      [this] {
        std::vector<journal::Record> records;
        std::string data = ::home_assistant::encode_ha_settings(get_settings());
        if (data.empty()) return records;  // memory ran out
        records.push_back(journal::make_own_record(get_settings_id(), journal::RecordKind::ha_settings,
                                                   ports_.record_time(), false, std::move(data)));
        return records;
      },
      [this, change_number, on_done = std::move(on_done)](shared::Result<void> result) {
        on_settings_saved(change_number, result, on_done);
      });
}

// The newest change's answer ends the pending settings: saved, they are the record's now; failed, the record's are
// in use again, except while the move is not saved (the owner's choices stay in use for this run, as before 6c). An
// older change's answer leaves them to the newer change's save. Any save while the move is not saved holds the moved
// choices (they are in the pending settings), so it sets the marker.
void HaSettingsController::on_settings_saved(uint32_t change, const shared::Result<void>& result, const Done& on_done) {
  if (change == change_count_ && (result || !is_move_unsaved_)) pending_.reset();
  if (!result) log("home assistant: settings not saved (" + std::string(shared::to_error_name(result.error())) + ")");
  const bool is_move_saved = result && is_move_unsaved_;
  if (is_move_saved) is_move_unsaved_ = false;
  refresh();
  if (is_move_saved) write_marker();
  if (on_done) on_done(result);
}

// A failed write is tried again at each refresh (every store change) for as long as this runs; only its first failure
// is logged. Should none succeed, the next start finds the record already holding NVS's choices and writes only the
// marker (move), so no later pick is overwritten.
void HaSettingsController::write_marker() {
  shared::SettingsStore settings{ports_.display_store};
  if (settings.write_setting(display::kHaMovedSetting, true)) {
    is_marker_unsaved_ = false;
    return;
  }
  if (!is_marker_unsaved_) log("home assistant: move marker not saved");
  is_marker_unsaved_ = true;
}

void HaSettingsController::change_choices(const std::function<void(display::HaChoices&)>& change, Done on_done) {
  change_settings(
      [&change](HaSettings& settings) {
        display::HaChoices choices = to_ha_choices(settings);
        change(choices);
        settings.presence_sensor = to_id_and_name(choices.presence);
        settings.reference_light = to_id_and_name(choices.light);
        settings.reference_max_pct = choices.reference_max_pct;
      },
      std::move(on_done));
}

std::vector<trigger::TriggerButton> HaSettingsController::get_triggers() const {
  return trigger::make_trigger_list(ports_.training.get_state());
}

void HaSettingsController::save_trigger(trigger::TriggerButton button, Done on_done) {
  if (button.id == journal::RecordId{}) {
    button.id = ports_.training.make_record_id();
    button.order = 0;
    for (const trigger::TriggerButton& shown : get_triggers()) {
      button.order = std::max<int32_t>(button.order, shown.order + 1);
    }
  }
  save(
      [this, button] {
        std::vector<journal::Record> records;
        const journal::RecordTime now = ports_.record_time();
        std::string data = trigger::encode_trigger(button);
        if (data.empty()) return records;
        records.push_back(journal::make_own_record(button.id, journal::RecordKind::trigger, now, false,
                                                   std::move(data)));
        if (!button.is_workout_music) return records;
        // One workout music: every other shown button marked so is unmarked in the same save.
        for (const journal::Record& record : ports_.training.get_state().triggers) {
          if (record.is_hidden || record.id == button.id) continue;
          shared::Result<trigger::TriggerButton> other = trigger::parse_trigger(record);
          if (!other || !other->is_workout_music) continue;
          other->is_workout_music = false;
          std::string other_data = trigger::encode_trigger(*other);
          if (other_data.empty()) return std::vector<journal::Record>{};
          records.push_back(
              journal::make_own_record(record.id, journal::RecordKind::trigger, now, false, std::move(other_data)));
        }
        return records;
      },
      std::move(on_done));
}

void HaSettingsController::delete_trigger(const journal::RecordId& id, Done on_done) {
  const std::vector<journal::Record>& triggers = ports_.training.get_state().triggers;
  const auto is_it = [&id](const journal::Record& record) { return record.id == id; };
  if (std::none_of(triggers.begin(), triggers.end(), is_it)) {
    if (on_done) on_done(std::unexpected(shared::Error::not_found));
    return;
  }
  save(
      [this, id] {
        std::vector<journal::Record> records;
        for (const journal::Record& record : ports_.training.get_state().triggers) {
          if (record.id != id) continue;
          records.push_back(
              journal::make_own_record(id, journal::RecordKind::trigger, ports_.record_time(), true, record.data));
        }
        return records;
      },
      std::move(on_done));
}

// A busy store (a set or a pull being written) is tried again kBusyRetryMs later, the records made anew (their time
// and what they keep as they are then). No records: memory ran out making them.
void HaSettingsController::save(std::function<std::vector<journal::Record>()> make_records, Done on_done) {
  std::vector<journal::Record> records = make_records();
  if (records.empty()) {
    if (on_done) on_done(std::unexpected(shared::Error::storage_failed));
    return;
  }
  ports_.training.save(std::move(records), [this, alive = std::weak_ptr<bool>(alive_), make_records,
                                            on_done](shared::Result<void> result) {
    if (alive.expired()) return;
    if (!result && result.error() == shared::Error::busy) {
      ports_.scheduler.post_delayed_job(kBusyRetryMs, [this, alive, make_records, on_done] {
        if (!alive.expired()) save(make_records, on_done);
      });
      return;
    }
    if (on_done) on_done(result);
  });
}

// NVS `display` without the marker (not_found: a store that cannot read it may hold it, so it never moves), holding a
// choice plan 6b stored: an entity id that is not empty, or a reference max (6b wrote it with every choice).
bool HaSettingsController::is_move_due() const {
  const shared::KvStore& store = ports_.display_store;
  const shared::Result<std::string> marker = store.read_string(display::kHaMovedSetting.key);
  if (marker || marker.error() != shared::Error::not_found) return false;
  return has_text(store, display::kPresenceEntitySetting.key) ||
         has_text(store, display::kReferenceLightEntitySetting.key) ||
         store.read_string(display::kReferenceMaxSetting.key).has_value();
}

// The old keys stay as they are (never erased); the marker only once a version with the moved choices is saved
// (on_settings_saved), so a failed save moves again at the next start. A record that already holds them (a move saved
// whose marker was not) gets only the marker: no new version, which would win over any pick made since.
void HaSettingsController::move() {
  const display::HaChoices moved = display::read_ha_choices(shared::SettingsStore{ports_.display_store});
  if (is_same_choices(to_ha_choices(get_settings()), moved)) {
    write_marker();
    return;
  }
  log("home assistant: moving the screen's choices into the settings record");
  is_move_unsaved_ = true;
  change_choices([&moved](display::HaChoices& choices) { choices = moved; });
}

}  // namespace app
