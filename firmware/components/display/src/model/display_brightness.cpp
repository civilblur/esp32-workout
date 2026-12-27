// Copied from esp32-music-display components/screen_schedule/src/model/display_brightness.cpp at 63816ace; changed:
// namespace display; texts out; to_brightness_step_pct, step_auto_dim_s and step_dim_by_pct are new.
#include "display/model/display_brightness.h"

#include <algorithm>

#include "display/model/display_schedule.h"
#include "display/model/option_step.h"
#include "display/model/screen_timeout.h"

namespace display {

int32_t make_brightness_pct(int32_t stored_pct) {
  const bool is_known = stored_pct >= kDisplayBrightnessMinPct && stored_pct <= kDisplayBrightnessMaxPct;
  return is_known ? stored_pct : kDisplayBrightnessMaxPct;
}

int32_t to_brightness_step_pct(int32_t slider_pct) {
  const int32_t stepped = (slider_pct + kDisplayBrightnessStepPct / 2) / kDisplayBrightnessStepPct *
                          kDisplayBrightnessStepPct;
  return std::clamp(stepped, kDisplayBrightnessMinPct, kDisplayBrightnessMaxPct);
}

int32_t make_auto_dim_s(int32_t stored_s) {
  return std::ranges::find(kAutoDimOptions, stored_s) != kAutoDimOptions.end() ? stored_s : 0;
}

int32_t make_dim_by_pct(int32_t stored_pct) {
  return std::ranges::find(kAutoDimLevelOptions, stored_pct) != kAutoDimLevelOptions.end() ? stored_pct : 0;
}

int32_t step_auto_dim_s(int32_t auto_dim_s, int32_t delta) {
  return step_option(kAutoDimOptions, make_auto_dim_s(auto_dim_s), delta, 0);
}

int32_t step_dim_by_pct(int32_t dim_by_pct, int32_t delta) {
  return step_option(kAutoDimLevelOptions, make_dim_by_pct(dim_by_pct), delta, 0);
}

int32_t to_dimmed_pct(int32_t brightness_pct, int32_t dim_by_pct) {
  const int32_t lowest_pct = std::min(kAutoDimPct, brightness_pct);
  if (make_dim_by_pct(dim_by_pct) == 0) return lowest_pct;
  const int32_t dimmed_pct =
      brightness_pct * (100 - dim_by_pct) / 100 / kDisplayBrightnessStepPct * kDisplayBrightnessStepPct;
  return std::max(lowest_pct, std::min(dimmed_pct, brightness_pct - kDisplayBrightnessStepPct));
}

float to_dim_fade_pct(float from_pct, int32_t to_pct, int64_t elapsed_ms, int64_t length_ms) {
  if (elapsed_ms <= 0) return from_pct;
  if (elapsed_ms >= length_ms) return static_cast<float>(to_pct);
  // A straight line in level: the level is already as the eye sees it (the board's backlight curve), so even steps
  // of level look even.
  const float share = static_cast<float>(elapsed_ms) / static_cast<float>(length_ms);
  return from_pct + (static_cast<float>(to_pct) - from_pct) * share;
}

int32_t to_applied_timeout_s(Presence presence, int32_t timeout_s, bool is_kept_on) {
  if (presence == Presence::vacant) return timeout_s > 0 ? timeout_s : static_cast<int32_t>(kWakeWindowMs / 1000);
  return is_kept_on ? 0 : timeout_s;
}

int32_t to_backlight_pct(const BacklightSettings& settings, bool is_due_on, Presence presence, int64_t presence_ms,
                         int64_t touch_idle_ms, int64_t now_ms, int64_t wake_until_ms, bool is_sleep_hours,
                         std::optional<int64_t> dim_idle_ms) {
  const bool is_idle = is_screen_idle(settings.timeout_s, to_timeout_idle_ms(presence, presence_ms, touch_idle_ms));
  if (!is_backlight_on(is_due_on, is_idle, now_ms, wake_until_ms)) return 0;
  const int32_t brightness_pct = make_brightness_pct(settings.brightness_pct);
  // Auto dim uses the same rule as the screen timeout: set, and that long without a touch.
  const bool can_dim = !settings.is_dim_in_sleep_hours_only || is_sleep_hours;
  if (can_dim && is_screen_idle(settings.auto_dim_s, dim_idle_ms.value_or(touch_idle_ms))) {
    return to_dimmed_pct(brightness_pct, settings.dim_by_pct);
  }
  return brightness_pct;
}

}  // namespace display
