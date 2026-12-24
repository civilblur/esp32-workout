#pragma once
// The ROUTINES tab (internal to the app slice): builds the view from the training store and the suggestion. It lives
// as long as the frame. Runs on the main loop.
#include "app/app.h"
#include "lvgl.h"
#include "routines/ui/routines_view.h"

namespace app::ui {

class RoutinesController {
 public:
  explicit RoutinesController(const AppPorts& ports);

  // ROUTINES' content area on show (empty), or nullptr for another tab or screen.
  void show(lv_obj_t* content);
  // Built again when it says something else (a new day), keeping the scroll.
  void refresh();

 private:
  routines::ui::RoutinesView make_view() const;

  AppPorts ports_;
  lv_obj_t* content_ = nullptr;
  routines::ui::RoutinesView shown_;
};

}  // namespace app::ui
