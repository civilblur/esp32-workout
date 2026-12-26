// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/relative_brightness.h at
// 63816ace; changed: namespace display; WHEN THE LIGHT IS OFF is the toggle *Screen off when the light is off* (no
// SCREEN AT MOST); no texts (the copy table's).
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace display {

// Light follow (GLOSSARY "Light follow"): the screen dims with a Home Assistant light. The brightness stays the one
// brightness setting and always applies (the screen ceiling); the reference light only scales the screen inside it,
// from the screen floor up to the brightness. With no light chosen nothing changes.

// Screen off when the light is off, at night only: on = screen_off (the default), off = screen_at_least (the screen
// floor). By day a light that is off gives the brightness.
enum class LightOffChoice { screen_off, screen_at_least };

inline constexpr int32_t kDefaultLightStrongestPct = 70;
inline constexpr int32_t kDefaultScreenLeastPct = 10;

struct RelativeBrightness {
  int32_t strongest_pct = kDefaultLightStrongestPct;  // reference max: this and above gives the brightness; 1 to 100
  int32_t least_pct = kDefaultScreenLeastPct;         // screen floor
  LightOffChoice off_choice = LightOffChoice::screen_off;
};

// What Home Assistant says of the light.
struct LightReading {
  int32_t level_pct = 0;        // 0 = off; on without a level = 100
  bool is_on_off_only = false;  // it can't be dimmed: the reference max means nothing
};

// A light's state and attributes: "off" → 0, "on" → its brightness (0–255) in percent, at least 1; anything else
// (unavailable, unknown) → nullopt. brightness_text is empty while off (Home Assistant's null); color_modes_text is the
// supported_color_modes list as JSON text.
std::optional<LightReading> to_light_reading(std::string_view state, std::string_view brightness_text,
                                             std::string_view color_modes_text);

int32_t make_strongest_pct(int32_t stored_pct);  // 1 to 100; any other value → the default
int32_t make_least_pct(int32_t stored_pct);      // kDisplayBrightnessMinPct to 100; any other value → the default
LightOffChoice make_light_off_choice(bool is_screen_off);

// The screen floor as used: never above the brightness.
int32_t to_used_least_pct(const RelativeBrightness& relative, int32_t brightness_pct);

// The screen's level for the light's: from the screen floor (light 0) in a straight line to brightness_pct (light at
// strongest_pct or above), to the nearest kDisplayBrightnessStepPct inside them. The light off (0): by day
// brightness_pct, at night the screen floor (with screen_off, the level a touch wakes it to).
int32_t to_relative_pct(const RelativeBrightness& relative, int32_t brightness_pct, int32_t light_pct, bool is_night);

// Whether the light keeps the screen off: off, at night, with screen_off chosen.
bool is_off_with_light(const RelativeBrightness& relative, int32_t light_pct, bool is_night);

// What the light follow page's NOW row says.
struct RelativeNow {
  std::optional<LightReading> light;  // nullopt = the light has given no level since the start
  bool is_light_available = false;  // false: Home Assistant not connected, or the light unavailable (the last level stays)
  bool is_kept_off = false;         // is_off_with_light: the screen is only lit by a wake
  int32_t screen_pct = 0;           // the level without auto-dim
};

}  // namespace display
