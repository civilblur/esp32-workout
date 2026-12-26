#pragma once
// GLOSSARY "Wake overlay" (internal to the app slice; esp32-music-display's show_wake_overlay, in its main there): while
// the backlight is off, a black layer over the whole screen takes the first touch, so nothing unseen is pressed; the
// touch only wakes the screen. A dimmed screen gets no overlay: a touch there undims it and still acts. Black: with the
// backlight off the LCD still holds its last frame, and a still frame held for hours can leave a faint image
// (docs/foundations/backlight-and-power.md). Runs on the main loop (the LVGL lock held on the device).
#include <functional>

#include "lvgl.h"

namespace app::ui {

class WakeOverlay {
 public:
  // on_wake: the touch that pressed the overlay (posted: never inside LVGL's own event).
  explicit WakeOverlay(std::function<void()> on_wake);
  ~WakeOverlay();
  WakeOverlay(const WakeOverlay&) = delete;
  WakeOverlay& operator=(const WakeOverlay&) = delete;

  // Shown while the backlight is off, gone while it is on. The finger that pressed the overlay waits for its release
  // before anything else takes a touch (LVGL: a pressed object deleted makes its input device wait for the release).
  void set_backlight_on(bool is_on);
  bool is_shown() const { return overlay_ != nullptr; }

 private:
  void show();
  void hide();

  std::function<void()> on_wake_;
  lv_obj_t* overlay_ = nullptr;  // on lv_layer_top; nullptr when hidden (or deleted with the top layer's children)
};

}  // namespace app::ui
