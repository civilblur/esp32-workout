#pragma once
// The Home Assistant settings behind the pages (GLOSSARY "Home Assistant settings", "Home Assistant choices",
// "Trigger record"): reads the newest `ha_settings` record and the `trigger` records from the training store, writes
// new versions through TrainingStore::save, and hands the choices in use to the screen (set_watched) and the media
// entities (and the Alarm speaker while the rest alarm is Speaker) to the media source (set_media) at start and on
// every store change (own writes and pulled records alike).
// At start it also moves the Home Assistant choices plan 6b kept in NVS `display` into the record, once (ruling R27).
// Pure: AppController (src/ui/app_controller.cpp) holds one, starts it in a normal start only (never in a safe
// start) and calls refresh after each store change; the pages call it through AppController. Main loop only.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "display/model/ha_choices.h"
#include "history/service/training_store.h"
#include "home_assistant/model/entity_options.h"
#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/service/ha_media_source.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"
#include "shared/model/error.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"
#include "trigger/model/trigger_record.h"

namespace app {

struct HaSettingsPorts {
  history::TrainingStore& training;
  shared::Scheduler& scheduler;
  std::function<journal::RecordTime()> record_time;  // a new version's time
  // NVS `display`: the keys plan 6b kept the choices under (read once by the move, never erased) and the marker.
  shared::KvStore& display_store;
  std::function<void(const display::HaChoices&)> set_watched;  // display::ScreenService::set_watched
  // home_assistant::HaMediaSource::set_entities. Empty: the app's media source is no Home Assistant player.
  std::function<void(const ::home_assistant::MediaWatch&)> set_media = {};
  std::function<void(std::string_view)> log = {};  // never an entity's name, a token or a network name
};

// The settings' choices as the screen takes them.
display::HaChoices to_ha_choices(const ::home_assistant::HaSettings& settings);
// What the media source watches: the media entities, and the Alarm speaker only while the rest alarm is Speaker.
::home_assistant::MediaWatch to_media_watch(const ::home_assistant::HaSettings& settings);

class HaSettingsController {
 public:
  using Done = std::function<void(shared::Result<void>)>;

  // A write the store answers busy (a set or a pull being written) is tried again after this long.
  static constexpr uint32_t kBusyRetryMs = 250;

  explicit HaSettingsController(HaSettingsPorts ports);
  ~HaSettingsController();
  HaSettingsController(const HaSettingsController&) = delete;
  HaSettingsController& operator=(const HaSettingsController&) = delete;

  // A normal start, the training store loaded: hands the record's choices and player on, then the move when due (NVS
  // `display` reads `ha_moved` as not_found and holds a presence sensor or reference light, or a reference max: one
  // version that takes those three and keeps every other field; `ha_moved` = 1 once that version is saved, so a failed
  // save moves again at the next start; until then the moved choices stay in use for this run, and the next save of
  // the settings that succeeds carries them and sets the marker). A failed marker write is tried again at each
  // refresh; a record that already holds NVS's choices gets only the marker, never a new version.
  void start();
  // The store changed: hands on what changed (nothing when the choices and the media watch stayed the same).
  void refresh();

  // The settings in use: a change not saved yet, else the record's (the defaults without one).
  ::home_assistant::HaSettings get_settings() const;
  display::HaChoices get_choices() const { return to_ha_choices(get_settings()); }

  // Writes one version of the `ha_settings` record (the seed's id) with the change, keeping every other field and
  // unknown key. The change is in use at once (get_settings, set_watched, set_media); a failed save goes back to the
  // record's (not while the move is unsaved: see start) and is logged. A change while one is saving is saved after
  // it. on_done gets the save's result.
  void change_settings(const std::function<void(::home_assistant::HaSettings&)>& change, Done on_done = {});
  void change_choices(const std::function<void(display::HaChoices&)>& change, Done on_done = {});

  // The trigger buttons shown (trigger::make_trigger_list): not hidden, by order, then label.
  std::vector<trigger::TriggerButton> get_triggers() const;
  // Writes the button. Without an id (journal::RecordId{}) it is a new one: a new id, order = the highest shown + 1
  // (0 for the first). Marked as the workout music, the same save unmarks every other button marked so.
  void save_trigger(trigger::TriggerButton button, Done on_done = {});
  // A delete is the hidden flag. not_found at once for a button the store does not hold.
  void delete_trigger(const journal::RecordId& id, Done on_done = {});

 private:
  void save(std::function<std::vector<journal::Record>()> make_records, Done on_done);
  void on_settings_saved(uint32_t change, const shared::Result<void>& result, const Done& on_done);
  bool is_move_due() const;
  void move();
  void write_marker();  // `ha_moved` = 1; is_marker_unsaved_ while it fails
  void log(std::string_view line) const;

  HaSettingsPorts ports_;
  std::shared_ptr<bool> alive_;
  std::optional<::home_assistant::HaSettings> pending_;  // changed, not saved yet
  bool is_move_unsaved_ = false;  // the move's choices are in pending_ and no save of them has succeeded yet
  bool is_marker_unsaved_ = false;  // the record holds the moved choices, the marker's write failed
  uint32_t change_count_ = 0;  // changes made: the answer to an older change's save keeps pending_
  std::optional<display::HaChoices> watched_;            // as last handed to set_watched
  std::optional<::home_assistant::MediaWatch> media_;  // as last handed to set_media
};

}  // namespace app
