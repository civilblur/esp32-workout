// ReminderTakeoverLayer: see reminder_takeover_layer.h.
#include "reminder_takeover_layer.h"

#include <memory>
#include <utility>

#include "reminder/ui/takeover_screen.h"

namespace app::ui {

ReminderTakeoverLayer::ReminderTakeoverLayer(shared::Scheduler& scheduler, std::function<void()> on_dismiss)
    : scheduler_(scheduler), on_dismiss_(std::move(on_dismiss)) {}

ReminderTakeoverLayer::~ReminderTakeoverLayer() {
  *alive_ = false;
  hide();
}

void ReminderTakeoverLayer::show(reminder::ui::TakeoverView view) {
  hide();
  view.on_dismiss = [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    scheduler_.post_job([this, alive] {
      if (!alive.expired() && on_dismiss_) on_dismiss_();
    });
  };
  lv_obj_t* root = reminder::ui::open_takeover(view);
  // Deleted with the top layer's children (the simulator clears it between scenarios): forget it.
  lv_obj_add_event_cb(
      root,
      [](lv_event_t* event) {
        auto* self = static_cast<ReminderTakeoverLayer*>(lv_event_get_user_data(event));
        if (self->root_ == lv_event_get_target(event)) self->root_ = nullptr;
      },
      LV_EVENT_DELETE, this);
  root_ = root;
}

void ReminderTakeoverLayer::hide() {
  if (root_ == nullptr) return;
  lv_obj_t* root = root_;
  root_ = nullptr;
  lv_obj_delete(root);
}

}  // namespace app::ui
