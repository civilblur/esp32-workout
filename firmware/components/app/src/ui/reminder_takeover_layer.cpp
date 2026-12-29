// ReminderTakeoverLayer: see reminder_takeover_layer.h.
#include "reminder_takeover_layer.h"

#include <memory>
#include <utility>

#include "reminder/ui/takeover_screen.h"

namespace app::ui {
namespace {

// Deleted with the top layer's children (the simulator clears it between scenarios): forget it.
void on_root_deleted(lv_event_t* event) {
  auto* self = static_cast<ReminderTakeoverLayer*>(lv_event_get_user_data(event));
  self->forget(static_cast<lv_obj_t*>(lv_event_get_target(event)));
}

}  // namespace

ReminderTakeoverLayer::ReminderTakeoverLayer(shared::Scheduler& scheduler, std::function<void()> on_dismiss)
    : scheduler_(scheduler), on_dismiss_(std::move(on_dismiss)) {}

// Freed with the app (the simulator between scenarios, and at its exit, after LVGL's helpers may be gone): the layer
// goes later, without this object.
ReminderTakeoverLayer::~ReminderTakeoverLayer() {
  *alive_ = false;
  if (root_ == nullptr) return;
  lv_obj_remove_event_cb_with_user_data(root_, on_root_deleted, this);
  lv_obj_delete_async(root_);
  root_ = nullptr;
}

void ReminderTakeoverLayer::forget(lv_obj_t* root) {
  if (root_ == root) root_ = nullptr;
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
  lv_obj_add_event_cb(root, on_root_deleted, LV_EVENT_DELETE, this);
  root_ = root;
}

void ReminderTakeoverLayer::hide() {
  if (root_ == nullptr) return;
  lv_obj_t* root = root_;
  root_ = nullptr;
  lv_obj_delete(root);
}

}  // namespace app::ui
