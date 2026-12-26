// WakeOverlay: see wake_overlay.h.
#include "wake_overlay.h"

#include <utility>

namespace app::ui {

WakeOverlay::WakeOverlay(std::function<void()> on_wake) : on_wake_(std::move(on_wake)) {}

WakeOverlay::~WakeOverlay() { hide(); }

void WakeOverlay::set_backlight_on(bool is_on) {
  if (is_on) {
    hide();
  } else {
    show();
  }
}

void WakeOverlay::show() {
  if (overlay_ != nullptr) return;
  lv_obj_t* overlay = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(overlay);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
  lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
  lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(
      overlay,
      [](lv_event_t* event) {
        auto* self = static_cast<WakeOverlay*>(lv_event_get_user_data(event));
        if (self->on_wake_) self->on_wake_();
      },
      LV_EVENT_PRESSED, this);
  // Deleted with the top layer's children (the simulator clears it between scenarios): forget it.
  lv_obj_add_event_cb(
      overlay,
      [](lv_event_t* event) {
        auto* self = static_cast<WakeOverlay*>(lv_event_get_user_data(event));
        if (self->overlay_ == lv_event_get_target(event)) self->overlay_ = nullptr;
      },
      LV_EVENT_DELETE, this);
  overlay_ = overlay;
}

void WakeOverlay::hide() {
  if (overlay_ == nullptr) return;
  lv_obj_t* overlay = overlay_;
  overlay_ = nullptr;
  lv_obj_delete(overlay);
}

}  // namespace app::ui
