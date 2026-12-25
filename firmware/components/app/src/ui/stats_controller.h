#pragma once
// The STATS tab (internal to the app slice): builds the view from the training store and the suggestion, and keeps the
// last choices in NVS `app`. It lives as long as the frame. Runs on the main loop.
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "app/app.h"
#include "history/ui/stats_view.h"
#include "journal/model/record.h"
#include "lvgl.h"
#include "ui_kit/widgets.h"

namespace app::ui {

class StatsController {
 public:
  explicit StatsController(const AppPorts& ports);
  ~StatsController();
  StatsController(const StatsController&) = delete;
  StatsController& operator=(const StatsController&) = delete;

  // STATS' content area on show (empty), or nullptr for another tab or screen.
  void show(lv_obj_t* content);
  // Built again on a new day: the ranges move with it.
  void refresh();
  // The training store changed: built again when it says something else.
  void update_data();

 private:
  history::ui::StatsView make_view();
  int32_t get_today_number() const;
  // Not inside the tap's own event: what was tapped goes with the old content.
  void post_rebuild();
  void rebuild();
  void fill(history::ui::StatsView view);  // into the empty content
  void open_picker();
  void set_mode(int32_t index);
  void set_range(int32_t index);
  void pick(const journal::RecordId& exercise_id);
  void keep(const char* key, std::string_view value);

  AppPorts ports_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  lv_obj_t* content_ = nullptr;
  history::ui::StatsChoice choice_;  // exercise_id: the one picked, which the view may not be able to show
  std::vector<journal::RecordId> exercises_;  // the picker's, as last shown
  std::optional<journal::RecordId> shown_exercise_;
  history::ui::StatsView shown_;  // what the tab was built from
  int32_t shown_day_ = 0;
  ui_kit::Layer picker_{};
};

}  // namespace app::ui
