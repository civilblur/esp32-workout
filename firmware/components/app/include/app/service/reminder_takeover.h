#pragma once
// GLOSSARY "Reminder takeover" (owner 2026-12-28: "You can show it on the monitor to take over the screen at large, so
// that it requires a manual tap to dismiss it, no need for home assistant sound, so this reminder can show from the
// sleep schedule yes"). When the day's reminder or heads-up is due (reminder/model/takeover.h's rule over
// reminder::get_reminder, as HOME works it out), the app shows it as a full-screen layer over whatever screen shows;
// only DISMISS closes it. Worked out at start, at every store change (a set logged here or on the web closes it), when
// the session screen opens or closes, and on every wall-clock minute (local midnight, the end of the sleep hours, a
// running session's end). It waits while a session runs or its screen is up, in the display's sleep hours (it comes
// when they end; with the schedule off, as soon as it is due) and while the clock is not set. A notice that appears
// wakes the screen for an alert wake until a touch, unless presence says the room is empty (presence wins: the screen
// stays dark, the takeover is there when someone comes back). Never a sound, never Home Assistant. DISMISS keeps that
// notice away for the rest of its day: kept in NVS `reminder` (reminder::kDismissedKey), so a restart does not show
// it again; a failed write keeps it away for the run. Nothing here touches the journal. AppController holds one from
// the first HOME (none in a safe start).
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>

#include "display/service/screen_service.h"
#include "history/model/training_state.h"
#include "journal/model/record_time.h"
#include "reminder/model/reminder.h"
#include "reminder/model/takeover.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"

namespace app {

struct ReminderTakeoverPorts {
  std::function<const history::TrainingState&()> get_state;
  shared::Scheduler& scheduler;
  std::function<journal::RecordTime()> record_time;
  display::ScreenControl& screen;  // the sleep hours, the alert wake
  shared::KvStore& store;          // NVS `reminder`
  std::function<bool()> is_vacant;             // presence says no one is there (unknown is not vacant)
  std::function<bool()> is_session_screen_up;  // the session screen shows
  // The layer, shown over whatever screen shows, or shown again with what it now says (another notice, other days).
  std::function<void(const reminder::ReminderView& view)> show;
  std::function<void()> hide;
  std::function<void(std::string_view)> log = {};
};

class ReminderTakeover {
 public:
  explicit ReminderTakeover(ReminderTakeoverPorts ports);
  ~ReminderTakeover();
  ReminderTakeover(const ReminderTakeover&) = delete;
  ReminderTakeover& operator=(const ReminderTakeover&) = delete;

  void start();    // the first look, then the minute ticks
  void refresh();  // a store change, the session screen opened or closed
  void dismiss();  // DISMISS: closed, and kept away for the rest of the day
  reminder::Notice get_shown() const { return shown_; }  // Notice::none: no takeover up

 private:
  void update();
  void post_tick();
  const std::optional<reminder::Dismissal>& get_dismissed();  // read once

  ReminderTakeoverPorts ports_;
  reminder::Notice shown_ = reminder::Notice::none;
  int32_t shown_day_ = 0;   // its day number
  int32_t shown_days_ = 0;  // the days since the last training day it says
  std::optional<reminder::Dismissal> dismissed_;
  bool is_dismissed_read_ = false;
  uint32_t tick_ = 0;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace app
