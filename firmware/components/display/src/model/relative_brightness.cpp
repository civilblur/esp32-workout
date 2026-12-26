// Copied from esp32-music-display components/screen_schedule/src/model/relative_brightness.cpp at 63816ace; changed:
// namespace display; the light-off choice is the toggle; texts out.
#include "display/model/relative_brightness.h"

#include <algorithm>
#include <cmath>

#include "display/model/display_brightness.h"
#include "home_assistant/model/entity_table.h"

namespace display {
namespace {

constexpr double kLightBrightnessMax = 255;  // Home Assistant's brightness attribute
constexpr std::string_view kOnOffModesText = "[\"onoff\"]";

}  // namespace

std::optional<LightReading> to_light_reading(std::string_view state, std::string_view brightness_text,
                                             std::string_view color_modes_text) {
  const bool is_on_off_only = color_modes_text == kOnOffModesText;
  if (state == "off") return LightReading{0, is_on_off_only};
  if (state != "on") return std::nullopt;
  const std::optional<double> brightness = home_assistant::parse_entity_number(brightness_text);
  if (!brightness) return LightReading{100, is_on_off_only};
  const double level = std::clamp(*brightness, 0.0, kLightBrightnessMax) / kLightBrightnessMax * 100;
  return LightReading{std::max<int32_t>(1, std::lround(level)), is_on_off_only};
}

int32_t make_strongest_pct(int32_t stored_pct) {
  return stored_pct >= 1 && stored_pct <= 100 ? stored_pct : kDefaultLightStrongestPct;
}

int32_t make_least_pct(int32_t stored_pct) {
  const bool is_known = stored_pct >= kDisplayBrightnessMinPct && stored_pct <= kDisplayBrightnessMaxPct;
  return is_known ? stored_pct : kDefaultScreenLeastPct;
}

LightOffChoice make_light_off_choice(bool is_screen_off) {
  return is_screen_off ? LightOffChoice::screen_off : LightOffChoice::screen_at_least;
}

int32_t to_used_least_pct(const RelativeBrightness& relative, int32_t brightness_pct) {
  return std::min(relative.least_pct, brightness_pct);
}

int32_t to_relative_pct(const RelativeBrightness& relative, int32_t brightness_pct, int32_t light_pct, bool is_night) {
  const int32_t least_pct = to_used_least_pct(relative, brightness_pct);
  if (light_pct <= 0) return is_night ? least_pct : brightness_pct;
  const int32_t strongest_pct = make_strongest_pct(relative.strongest_pct);
  const double ratio = std::min(1.0, static_cast<double>(light_pct) / strongest_pct);
  const double exact_pct = least_pct + ratio * (brightness_pct - least_pct);
  const auto step_count = static_cast<int32_t>(std::lround(exact_pct / kDisplayBrightnessStepPct));
  return std::clamp(step_count * kDisplayBrightnessStepPct, least_pct, brightness_pct);
}

bool is_off_with_light(const RelativeBrightness& relative, int32_t light_pct, bool is_night) {
  return light_pct <= 0 && is_night && relative.off_choice == LightOffChoice::screen_off;
}

}  // namespace display
