// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/screen_timeout.h at
// 63816ace; changed: namespace display; the texts are the copy table's (display/ui/screen_views.h); no TIMEOUT toggle
// (esp32-music-display's status panel button: this project has none); step_timeout_s for the SETTINGS stepper.
#pragma once

#include <array>
#include <cstdint>

namespace display {

// GLOSSARY "Screen timeout" (on screen: Screen off after): seconds without a touch before the backlight turns off,
// shortest first; 0 = always on, the last step and the default.
inline constexpr std::array<int32_t, 7> kScreenTimeoutOptions = {30, 60, 5 * 60, 10 * 60, 60 * 60, 120 * 60, 0};

int32_t make_timeout_s(int32_t stored_s);  // one of kScreenTimeoutOptions; any other value → 0 (always on)
// Idle: a timeout is set and no touch for that long.
bool is_screen_idle(int32_t timeout_s, int64_t touch_idle_ms);
// The option delta steps away in kScreenTimeoutOptions' order (− shorter, + longer, always on the longest), never past
// either end.
int32_t step_timeout_s(int32_t timeout_s, int32_t delta);
bool can_step_timeout(int32_t timeout_s, int32_t delta);  // a step that way changes it

}  // namespace display
