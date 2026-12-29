#pragma once
// The reminder takeover's layer on the screen (internal to the app slice; GLOSSARY "Reminder takeover"): the one up,
// shown again in place when it says something else, gone at hide. DISMISS is handed on posted, never inside LVGL's own
// event (its answer deletes the layer). Runs on the main loop (the LVGL lock held on the device).
#include <functional>
#include <memory>

#include "lvgl.h"
#include "reminder/ui/takeover_view.h"
#include "shared/port/scheduler.h"

namespace app::ui {

class ReminderTakeoverLayer {
 public:
  ReminderTakeoverLayer(shared::Scheduler& scheduler, std::function<void()> on_dismiss);
  ~ReminderTakeoverLayer();
  ReminderTakeoverLayer(const ReminderTakeoverLayer&) = delete;
  ReminderTakeoverLayer& operator=(const ReminderTakeoverLayer&) = delete;

  void show(reminder::ui::TakeoverView view);  // the view's on_dismiss is this layer's
  void hide();
  bool is_shown() const { return root_ != nullptr; }
  void forget(lv_obj_t* root);  // its root was deleted from outside (the top layer cleared)

 private:
  shared::Scheduler& scheduler_;
  std::function<void()> on_dismiss_;
  lv_obj_t* root_ = nullptr;  // nullptr when hidden (or deleted with the top layer's children)
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace app::ui
