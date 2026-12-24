#include "ui_kit/tap_guard.h"

#include <array>
#include <cstddef>

#include "ui_kit/tap_travel.h"

namespace ui_kit {
namespace {

// One per guarded device (the panel, the simulator's finger, the serial finger), so their presses never mix: the
// device's own read callback, and the travel of its press as that callback reads it.
struct Guard {
  lv_indev_t* touch = nullptr;
  lv_indev_read_cb_t read_cb = nullptr;
  TapTravel travel;
};
constexpr size_t kMaxGuards = 4;
std::array<Guard, kMaxGuards> guards;  // input devices are never deleted

Guard* find_guard(const lv_indev_t* touch) {
  for (Guard& guard : guards) {
    if (guard.touch == touch) return &guard;
  }
  return nullptr;
}

// The device's read, then its point noted: every point of a press, not only the ones LVGL sends events for (it sends
// PRESSING only to the object, never to the device's own callbacks).
void on_guarded_read(lv_indev_t* touch, lv_indev_data_t* data) {
  Guard* guard = find_guard(touch);
  if (guard == nullptr) return;
  guard->read_cb(touch, data);
  note_tap_read(guard->travel, data->state == LV_INDEV_STATE_PRESSED, data->point.x, data->point.y);
}

void on_click(lv_event_t* event) {
  lv_indev_t* touch = static_cast<lv_indev_t*>(lv_event_get_target(event));
  const Guard& guard = *static_cast<const Guard*>(lv_event_get_user_data(event));
  if (is_tap_drag(guard.travel, kTapSlopPx)) lv_indev_stop_processing(touch);  // a drag: no click for the object
}

}  // namespace

void start_tap_guard(lv_indev_t* touch) {
  if (touch == nullptr || find_guard(touch) != nullptr) return;
  Guard* guard = find_guard(nullptr);
  const lv_indev_read_cb_t read_cb = lv_indev_get_read_cb(touch);
  if (guard == nullptr || read_cb == nullptr) {
    LV_LOG_WARN("tap guard: no room or no read callback");
    return;
  }
  *guard = {.touch = touch, .read_cb = read_cb, .travel = {}};
  lv_indev_set_read_cb(touch, on_guarded_read);
  lv_indev_set_scroll_limit(touch, kTapSlopPx);  // a scroll starts where a tap ends: jitter under it stays a tap
  for (const lv_event_code_t code : {LV_EVENT_SHORT_CLICKED, LV_EVENT_CLICKED}) {
    lv_indev_add_event_cb(touch, on_click, code, guard);
  }
}

}  // namespace ui_kit
