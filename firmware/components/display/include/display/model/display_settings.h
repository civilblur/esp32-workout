// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/screen_schedule_settings.h
// at 63816ace; changed: namespace display, NVS namespace `display` (spec 6b "Settings"); only the backlight's keys: no
// clock, time zone, rotation, colour or TIMEOUT toggle. Light follow's `rel_least` and `rel_light_off` and the presence
// and light entities come with plan 6b (the entities in the Home Assistant settings record, 6c).
#pragma once

#include <cstdint>

#include "shared/model/setting.h"

namespace display {

// The NVS namespace the device keeps these in (device only: the web app never sets the screen, REQUIREMENTS Y11).
inline constexpr const char* kDisplayStoreNamespace = "display";

// The sleep schedule (GLOSSARY "Sleep schedule"). Minutes outside 0–1439 read as the default.
inline constexpr shared::Setting<bool> kScheduleEnabledSetting{"enabled", false};
inline constexpr shared::Setting<int32_t> kScheduleOffMinuteSetting{"off_minute", 23 * 60};
inline constexpr shared::Setting<int32_t> kScheduleOnMinuteSetting{"on_minute", 7 * 60};
// STAY ON WHILE SOMEONE IS THERE: the sleep hours give way while the presence sensor says occupied (default off).
inline constexpr shared::Setting<bool> kScheduleOnWhileOccupiedSetting{"on_if_occupied", false};
// Screen off after: seconds without a touch before the backlight turns off (kScreenTimeoutOptions); 0 = always on,
// and any other value reads as 0.
inline constexpr shared::Setting<int32_t> kScreenTimeoutSetting{"timeout_s", 0};
// Brightness in percent, kDisplayBrightnessMinPct to 100; any other value reads as 100.
inline constexpr shared::Setting<int32_t> kDisplayBrightnessSetting{"brightness_pct", 100};
// DIM AFTER: seconds without a touch before the backlight fades to the dimmed level (kAutoDimOptions); 0 = never, and
// any other value reads as 0.
inline constexpr shared::Setting<int32_t> kAutoDimSetting{"auto_dim_s", 0};
// DIM BY: percent of the brightness taken away (kAutoDimLevelOptions); 0 = the lowest level (kAutoDimPct), and any
// other value reads as 0.
inline constexpr shared::Setting<int32_t> kAutoDimLevelSetting{"auto_dim_by_pct", 0};
// SLEEP HOURS ONLY: auto-dim only in the sleep hours (owner on esp32-music-display: with presence keeping the screen
// on at night). Off by default: auto-dim at any hour.
inline constexpr shared::Setting<bool> kAutoDimSleepHoursOnlySetting{"dim_sleep_only", false};

}  // namespace display
