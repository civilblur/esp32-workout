#pragma once
// HOME and the session pill (internal to the app slice): builds the views from the training store and keeps them up to
// date. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/app.h"
#include "history/model/home_summary.h"
#include "history/ui/home_screen.h"
#include "lvgl.h"
#include "reminder/model/reminder.h"
#include "ui_kit/widgets.h"

namespace app::ui {

class HomeController {
 public:
  struct Hooks {
    std::function<void()> on_pill_changed;  // the status bar's pill has other words
    // HOME, the pill or OTHER ROUTINE asks for the session screen: a routine's, or the running session's (its routine
    // may be gone: SessionController).
    std::function<void(const std::optional<journal::RecordId>& routine_id, int32_t variant_index)> open_session;
    // The shown live state (app::ShownLiveState): the pill, the card, the tick and the pill's tap follow it. None: the
    // board's own decision.
    std::function<session::LiveState(const history::TrainingState& state, int64_t now_ms)> get_live;
  };

  // The clock service must be started (record_time). The app calls refresh when the training store changes.
  HomeController(const AppPorts& ports, Hooks hooks);
  ~HomeController();
  HomeController(const HomeController&) = delete;
  HomeController& operator=(const HomeController&) = delete;

  // HOME's content area on show (empty), or nullptr for another tab or screen.
  void show(lv_obj_t* content);
  // Reads the store and the time again: HOME is rebuilt when it says something else, the pill follows.
  void refresh();

  const std::string& get_pill_text() const { return pill_text_; }
  bool can_open_pill() const { return can_open_pill_; }  // false: the pill takes no tap
  void open_running_session();

 private:
  void update(bool is_forced);
  void post_tick(const history::HomeSummary& summary, int64_t now_ms);
  void open_other();
  void open_session(const std::optional<journal::RecordId>& routine_id, int32_t variant_index);
  history::HomeSummary make_summary(journal::RecordTime now) const;

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  lv_obj_t* content_ = nullptr;
  std::string shown_key_;  // what HOME on show says
  std::optional<journal::RecordId> shown_routine_;  // the routine the split bar opens: OTHER ROUTINE leaves it out
  std::string pill_text_;
  bool can_open_pill_ = false;
  ui_kit::Layer layer_{nullptr, nullptr};
  uint32_t tick_ = 0;  // the newest posted tick; older ones do nothing
};

}  // namespace app::ui
