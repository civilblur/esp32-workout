// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/screen_schedule_settings.h
// at 63816ace; changed: namespace display, NVS namespace `display` (spec 6b "Settings"); only the backlight's keys and
// the rotation (added 2026-12-28): no clock, time zone, colour or TIMEOUT toggle; `rel_light_off` is the toggle's
// bool; the presence sensor, reference light and reference max were kept here until the Home Assistant settings
// record (6c), which took them.
#pragma once

#include <cstdint>
#include <string>

#include "display/model/relative_brightness.h"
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
// Light follow's screen floor in percent, kDisplayBrightnessMinPct to 100; any other value reads as the default
// (make_least_pct).
inline constexpr shared::Setting<int32_t> kScreenFloorSetting{"rel_least", kDefaultScreenLeastPct};
// Screen off when the light is off (make_light_off_choice): on = the screen off, off = at the screen floor.
inline constexpr shared::Setting<bool> kLightOffScreenOffSetting{"rel_light_off", true};
// Screen rotation in degrees (kScreenRotationsDeg, display/model/screen_rotation.h); any other value reads as 0. The
// device turns the picture from it before the boot screen (main/app_main.cpp), the screen service at each change.
inline constexpr shared::Setting<int32_t> kScreenRotationSetting{"rotation_deg", 0};

// Where plan 6b kept the Home Assistant choices (model/ha_choices.h; an empty entity id = none). Since plan 6c they
// live in the `ha_settings` record: the app's first 6c start moves them there once and sets kHaMovedSetting (ruling
// R27). The keys are never erased and never read again after the move.
inline const shared::Setting<std::string> kPresenceEntitySetting{"presence_entity", ""};
inline const shared::Setting<std::string> kPresenceNameSetting{"presence_name", ""};
inline const shared::Setting<std::string> kReferenceLightEntitySetting{"rel_light", ""};
inline const shared::Setting<std::string> kReferenceLightNameSetting{"rel_light_name", ""};
inline constexpr shared::Setting<int32_t> kReferenceMaxSetting{"rel_strongest", kDefaultLightStrongestPct};
// Set (1) once the choices above are saved in the `ha_settings` record (app/service/ha_settings_controller.h).
inline constexpr shared::Setting<bool> kHaMovedSetting{"ha_moved", false};

}  // namespace display
