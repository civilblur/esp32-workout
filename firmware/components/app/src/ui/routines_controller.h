#pragma once
// The ROUTINES tab (internal to the app slice): builds the view from the training store and the suggestion. It lives
// as long as the frame. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>

#include "app/app.h"
#include "journal/model/record.h"
#include "lvgl.h"
#include "routines/ui/routines_view.h"

namespace app::ui {

class RoutinesController {
 public:
  struct Hooks {
    std::function<void(journal::RecordId)> open_editor;  // a row was tapped: the editor takes the tab's place
    std::function<void()> open_new;                      // ADD ROUTINE
  };

  RoutinesController(const AppPorts& ports, Hooks hooks);
  ~RoutinesController();
  RoutinesController(const RoutinesController&) = delete;
  RoutinesController& operator=(const RoutinesController&) = delete;

  // ROUTINES' content area on show (empty), or nullptr for another tab or screen.
  void show(lv_obj_t* content);
  // Built again when it says something else (a new day), keeping the scroll.
  void refresh();
  // Puts the list back where it was when it was left for the editor.
  void restore_scroll();

 private:
  routines::ui::RoutinesView make_view();
  // The editor in the tab's place, not inside the tap's own event.
  void open_page(std::function<void()> open);

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  int32_t kept_scroll_ = 0;
  lv_obj_t* content_ = nullptr;
  routines::ui::RoutinesView shown_;
};

}  // namespace app::ui
