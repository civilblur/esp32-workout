// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/presence.h at 63816ace;
// changed: namespace display.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "home_assistant/model/entity_options.h"

namespace display {

// Presence (GLOSSARY "Presence"): whether someone is in the room, from the presence sensor (plan 6b: a Home Assistant
// binary sensor). It changes what the screen timeout counts from (to_backlight_pct): occupied, the timeout doesn't
// run; vacant, it counts from the later of the room going vacant and the last touch, and applies even while kept on
// or with Never (to_applied_timeout_s; owner 2026-12-26). unknown (no sensor, none reported yet, the sensor unavailable
// or unknown, Home Assistant not connected; ScreenService keeps no last state) is ignored: the timeout counts from the
// last touch, or from when presence became unknown while the screen was on, whichever is later.
enum class Presence { unknown, occupied, vacant };

// The presence picker lists only these: binary sensors whose device class says someone is there.
inline constexpr std::array<std::string_view, 3> kPresenceDeviceClasses = {"occupancy", "presence", "motion"};

// A binary sensor in home_assistant::kPresenceDomains whose device class is one of kPresenceDeviceClasses.
bool is_presence_sensor(const home_assistant::EntityOption& option);
// A binary sensor's state: "on" → occupied, "off" → vacant, anything else (unavailable, unknown) → unknown.
Presence to_presence(std::string_view state);
std::string_view to_presence_text(Presence presence);  // "occupied" | "vacant" | "unknown" (the log)
// What the screen timeout counts (one timeout): occupied → 0, it doesn't run; vacant or unknown → since the later of
// presence_ms (vacant: since the room went vacant; unknown: since presence became unknown while the screen was on, else
// as long as touch_idle_ms or longer) and the last touch.
int64_t to_timeout_idle_ms(Presence presence, int64_t presence_ms, int64_t touch_idle_ms);

}  // namespace display
