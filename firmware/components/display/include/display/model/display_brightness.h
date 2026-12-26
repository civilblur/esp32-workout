// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/display_brightness.h at
// 63816ace; changed: namespace display; the texts are the copy table's (display/ui/screen_views.h), so the option
// lists hold numbers only; step_auto_dim_s and step_dim_by_pct for the
// Auto-dim page's steppers.
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "display/model/presence.h"

namespace display {

// GLOSSARY "Brightness": the backlight's level while the screen is on and not dimmed, in percent, chosen on the
// brightness page's slider in steps of kDisplayBrightnessStepPct. Never below kDisplayBrightnessMinPct, so the screen
// stays readable.
inline constexpr int32_t kDisplayBrightnessMinPct = 10;
inline constexpr int32_t kDisplayBrightnessMaxPct = 100;
inline constexpr int32_t kDisplayBrightnessStepPct = 5;

// Auto-dim: after this long without a touch the backlight fades down to the dimmed level (to_dimmed_pct) over
// kDimFadeMs and stays there until the next touch. kAutoDimPct is the lowest level (very low, still readable in the
// dark): DIM BY Lowest, the default, and the floor of every other choice.
inline constexpr int32_t kAutoDimPct = 5;

// The dim fade (GLOSSARY "Dim fade"; owner on esp32-music-display: gradually over 1 minute, not at once), one step
// every kDimFadeStepMs: small enough that no step shows (at most 1.5 % of the light, at the dark end).
inline constexpr int64_t kDimFadeMs = 60'000;
inline constexpr uint32_t kDimFadeStepMs = 100;

// The follow fade (GLOSSARY "Follow fade, dim fade"): the screen goes to a new level light follow gave it over this
// long, one step every kFollowFadeStepMs.
inline constexpr int64_t kFollowFadeMs = 1'000;
inline constexpr uint32_t kFollowFadeStepMs = 30;

// DIM BY: how much of the brightness auto-dim takes away, in the stepper's order (− dims less, + more); 0 = down to
// the lowest level, kAutoDimPct (Lowest, the default).
inline constexpr std::array<int32_t, 4> kAutoDimLevelOptions = {25, 50, 75, 0};

// DIM AFTER: seconds without a touch before the screen dims, in the stepper's order; 0 = never (the default; owner on
// esp32-music-display: NEVER, not OFF), at the + end as Screen off after's Never (UX review 2026-12-26: "Dim later"
// from 10 min is never, "Dim sooner" never gives Never).
inline constexpr std::array<int32_t, 6> kAutoDimOptions = {15, 30, 60, 5 * 60, 10 * 60, 0};

// What decides the backlight's level, besides the time without a touch.
struct BacklightSettings {
  int32_t timeout_s = 0;          // screen timeout; 0 = always on
  int32_t auto_dim_s = 0;         // auto dim; 0 = off
  int32_t dim_by_pct = 0;         // the auto-dim level (kAutoDimLevelOptions); 0 = the lowest level
  int32_t brightness_pct = kDisplayBrightnessMaxPct;
  bool is_dim_in_sleep_hours_only = false;  // SLEEP HOURS ONLY: auto dim only in the schedule's off hours
};

// A stored brightness from kDisplayBrightnessMinPct to kDisplayBrightnessMaxPct stays; any other value → 100.
int32_t make_brightness_pct(int32_t stored_pct);
// A slider's value on the brightness steps: rounded to kDisplayBrightnessStepPct, inside the range.
int32_t to_brightness_step_pct(int32_t slider_pct);
int32_t make_auto_dim_s(int32_t stored_s);    // one of kAutoDimOptions; any other value → 0 (off)
int32_t make_dim_by_pct(int32_t stored_pct);  // one of kAutoDimLevelOptions; any other value → 0 (lowest)
// The option delta steps away in the list's order, never past either end.
int32_t step_auto_dim_s(int32_t auto_dim_s, int32_t delta);
int32_t step_dim_by_pct(int32_t dim_by_pct, int32_t delta);

// The auto-dimmed level for a brightness: dim_by_pct less, down to a whole kDisplayBrightnessStepPct (80 % less 50 % =
// 40 %); never below kAutoDimPct and always at least one step below the brightness (and so the lowest level at 10 %).
// dim_by_pct 0: kAutoDimPct.
int32_t to_dimmed_pct(int32_t brightness_pct, int32_t dim_by_pct);

// A fade's level elapsed_ms after it started: from_pct at 0, to_pct from length_ms on (the dim fade's by default). A
// straight line in level, which is even to the eye: the board's backlight curve (board/model/backlight_curve.h) turns
// the level into the LED's power, so the light falls fast while bright and slowly near the dark end.
float to_dim_fade_pct(float from_pct, int32_t to_pct, int64_t elapsed_ms, int64_t length_ms = kDimFadeMs);

// The screen timeout that applies, in seconds (0 = none): a vacant room (the sensor's real "off") always has one, even
// while kept on: Screen off after, or kWakeWindowMs with Never (owner 2026-12-26: presence has priority, no need to
// keep the screen on with no one there); otherwise Screen off after, none while kept on (the session hold). Occupied:
// to_timeout_idle_ms stops it.
int32_t to_applied_timeout_s(Presence presence, int32_t timeout_s, bool is_kept_on);

// The backlight's level now (the dim fade's end while it runs), the first rule that applies: 0 in the schedule's off
// hours (is_due_on false) outside the wake window; 0 after the screen timeout (settings.timeout_s, as
// to_applied_timeout_s gives it: a vacant room's applies even while kept on), counted as to_timeout_idle_ms says
// (presence), outside the wake window; to_dimmed_pct after auto_dim_s without a touch (with
// is_dim_in_sleep_hours_only, only while is_sleep_hours: lit by presence or the wake window); else the chosen
// brightness. touch_idle_ms: since the last touch,
// or since someone arrived (ScreenService counts an arrival as a touch for the timeout); presence_ms: how long presence
// has been what it is now (to_timeout_idle_ms); dim_idle_ms: what auto-dim counts, when not touch_idle_ms (an arrival
// wakes the screen at the dim level; only a touch or an alert brings back the brightness).
int32_t to_backlight_pct(const BacklightSettings& settings, bool is_due_on, Presence presence, int64_t presence_ms,
                         int64_t touch_idle_ms, int64_t now_ms, int64_t wake_until_ms, bool is_sleep_hours = false,
                         std::optional<int64_t> dim_idle_ms = std::nullopt);

}  // namespace display
