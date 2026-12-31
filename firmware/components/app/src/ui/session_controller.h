#pragma once
// The session screen (internal to the app slice): builds its view from the training store, writes the sets and keeps
// the rest timer going. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/app.h"
#include "app/service/ha_settings_controller.h"
#include "app/service/rest_minute.h"
#include "app/model/session_follow.h"
#include "app/service/shown_live_state.h"
#include "app/ui/trigger_taps.h"
#include "copy/copy.h"
#include "journal/model/record.h"
#include "session/model/live_state.h"
#include "lvgl.h"
#include "media_slot_hold.h"
#include "session/ui/dumbbell_view.h"
#include "session/ui/session_screen.h"
#include "session/ui/session_view.h"

namespace app::ui {

inline constexpr int32_t kWeightStepG = 250;
// After a saved set LOG stays inert this long: a finger's double tap must log one set.
inline constexpr uint32_t kLogHoldOffMs = 1000;

class SessionController {
 public:
  struct Hooks {
    std::function<void()> on_home;  // ‹ HOME; may free the controller
    // A set was saved: LOG holds off until this uptime. Called even when the screen is closed by then.
    std::function<void(int64_t until_uptime_ms)> on_hold_off;
    // The shown live state (app::ShownLiveState); none: the board's own decision.
    std::function<session::LiveState(const history::TrainingState& state, int64_t now_ms)> get_live;
  };

  // hold_off_until_ms: the uptime until which LOG stays inert after a set saved on an earlier screen (0: none).
  // routine_id: the routine to do, or the running session's (none, unknown here, or with nothing to show: the screen
  // lists the exercises that session logged, so its sets can still be added to and undone).
  // ha_settings: the Home Assistant settings in use (the chosen player, auto workout music), as MUSIC reads them;
  // AppController's, which outlives this and every write's answer.
  SessionController(const AppPorts& ports, const HaSettingsController& ha_settings,
                    const std::optional<journal::RecordId>& routine_id, int32_t variant_index,
                    int64_t hold_off_until_ms, Hooks hooks);
  ~SessionController();
  SessionController(const SessionController&) = delete;
  SessionController& operator=(const SessionController&) = delete;

  // Builds and loads the screen; the caller owns it. False when the routine has no exercise to show.
  bool open();
  // The store or Home Assistant's status changed: the media bar (its WORKOUT MUSIC button, why there is no player).
  void refresh_media() { update_media(); }
  // The store or the shown live state changed (a pull, a live message, an own write): the shown variant unless an own
  // variant write is in flight, the selection moved to the shown next exercise after another device's later set
  // (app::SessionFollow), the media bar, a redraw.
  void refresh();

 private:
  struct Values {
    int32_t weight_g = 0;
    int32_t reps = 0;
  };
  // One exercise of the list as the store has it now.
  struct Item {
    const exercises::Exercise* exercise;
    routines::RoutineEntry entry;
    bool is_variant;
    int32_t done;
  };
  struct Now {
    journal::RecordTime time;
    const routines::Routine* routine = nullptr;  // nullptr: none or unknown
    std::optional<journal::RecordId> session_id;  // the running session of this routine
    int64_t session_ends_at_ms = 0;  // the shown session's end
    std::vector<Item> items;
    const session::LoggedSet* last = nullptr;  // the session's last set on the board: UNDO and the prefill only
    session::LiveState live;                   // the shown live state, worked out once per read
    // The shown session's rest (the server's while online, the board's decision offline): what the readout shows.
    struct Rest {
      journal::RecordId set_id;
      int64_t ends_at_ms = 0;
      int64_t total_ms = 0;
    };
    std::optional<Rest> rest;
  };

  Now read() const;
  int32_t find_selected(const Now& now) const;
  Values get_values(const Now& now, const Item& item) const;
  const session::LoggedSet* find_last_of(const Now& now, const journal::RecordId& exercise_id) const;
  // The shown live state (Hooks::get_live), else the board's own decision, at `now_ms`.
  session::LiveState get_live(int64_t now_ms) const;
  // The rest +1 MIN acts on: the shown session's rest's set (its last set without a rest); else this screen's last set.
  std::optional<RestTarget> find_minute_target(const Now& now) const;
  session::ui::SessionView make_view(const Now& now);
  void update();
  void add_media_bar();
  void update_media();
  media::ui::MediaView make_media_view() const;
  // The media bar's trigger buttons (GLOSSARY "Media bar"): bar_buttons_ read again, and their view.
  media::ui::BarTriggersView make_bar_triggers_view();
  void tap_bar_trigger(const journal::RecordId& id);
  void post_tick(const Now& now, bool has_rest);
  void hold_off(int64_t ms);

  void select(int32_t index);
  void set_variant(int32_t variant_index);
  void step(int32_t weight_steps, int32_t rep_steps);
  void log_set();
  void undo();
  void add_minute();
  history::TrainingStore::Done on_minute_written();
  void open_how_to();
  void open_dumbbell();
  session::ui::DumbbellView make_dumbbell_view(const Now& now, const Item& item) const;
  void step_dumbbell(int32_t direction);
  const session::Handle* find_handle(const exercises::Exercise& exercise) const;
  void use_weight(const journal::RecordId& exercise_id, int32_t weight_g);
  void fail(shared::Error error);
  void log(std::string_view line) const;

  AppPorts ports_;
  const HaSettingsController& ha_settings_;
  // What this screen asks of the screen's rules (plan 6b: the controllers take ScreenControl, so a double can stand in).
  display::ScreenControl& screen_control_;
  std::optional<journal::RecordId> routine_id_;
  int32_t variant_index_;
  int64_t hold_off_until_ms_;
  Hooks hooks_;
  SessionFollow follow_;
  bool is_variant_write_pending_ = false;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  lv_obj_t* screen_ = nullptr;  // until it is deleted
  lv_obj_t* media_bar_ = nullptr;  // on screen_, and gone with it
  MediaSlotHold media_hold_;
  TriggerTaps taps_;  // the media bar's trigger buttons'
  std::vector<trigger::TriggerButton> bar_buttons_;  // as the media bar shows them
  RestMinute rest_minute_;  // +1 MIN, kept while another write is in flight
  std::optional<journal::RecordId> selected_;  // the exercise
  std::map<journal::RecordId, Values> values_;  // what the form was set to, per exercise, until logged
  std::optional<copy::CopyId> error_;
  bool is_holding_off_ = false;
  session::ui::DumbbellLayerRef dumbbell_layer_;  // the open dumbbell layer (it knows when it has closed)
  std::optional<journal::RecordId> dumbbell_exercise_;  // whose weight it shows
  bool is_keeping_screen_on_ = false;  // set_kept_on(true) was called: the destructor lets go
  uint32_t tick_ = 0;  // the newest posted tick; older ones do nothing
};

}  // namespace app::ui
