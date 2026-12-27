#pragma once
// What the light follow page shows (LightFollow.dc.html; GLOSSARY "Light follow", "Light follow readout"), as plain
// data with every word from the copy table: no LVGL. Built from the ScreenService and the Home Assistant choices (the
// light's name: the service keeps only ids); the app's controller adds the callbacks.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "display/model/ha_choices.h"
#include "display/service/screen_service.h"
#include "display/ui/screen_views.h"
#include "home_assistant/service/entity_picker_source.h"
#include "ui_kit/widget_specs.h"

namespace display::ui {

// Light follow is on: a reference light is chosen and Home Assistant is logged in (logged out stops it, ruling R3).
bool is_following_light(const ScreenService& screen);

// The picker REFERENCE LIGHT opens: lights (kLightDomains) with their states, None pinned first (light follow off).
home_assistant::PickerSpec make_reference_light_picker_spec();

// One slider: its label, where its knob stands, and the value's words at its right.
struct LightFollowSlider {
  std::string label;
  int32_t value = 0;
  int32_t min = 0;
  int32_t max = 100;
  std::string value_text;  // "70 %"
  std::function<void(int32_t)> on_slide = {};    // the slider's value while it moves
  std::function<void(int32_t)> on_release = {};  // the value the finger leaves it at
};

// What the page holds under the REFERENCE LIGHT row: the light follow parts, or only lines (no light, logged out).
enum class LightFollowState { following, no_light, logged_out };

// LIGHT 35 % → SCREEN 60 %: each side a label over its number and unit (the copy's "{0} %" spacing). A word (Off, On,
// –) has no unit.
struct LightFollowReadout {
  std::string light_label;  // Light
  std::string light_value;
  std::string light_unit;
  std::string screen_label;  // Screen
  std::string screen_value;
  std::string screen_unit;
  bool is_light_dimmed = false;  // Home Assistant or the light away: the last level kept
};

struct LightFollowView {
  std::string title;  // the header's
  std::string back;
  std::string light_label;  // REFERENCE LIGHT
  std::string light_name;   // the light's name, or None
  LightFollowState state = LightFollowState::no_light;
  std::vector<ScreenNote> notes;  // under the row, outside following
  bool is_dimmable = true;  // false: a light that can only be on or off: no REFERENCE MAX, no chart
  LightFollowSlider reference_max;
  LightFollowSlider floor;    // never above the ceiling: a higher one shows the ceiling
  LightFollowSlider ceiling;  // the brightness
  std::string light_off_label;   // Screen off when the light is off
  std::string light_off_detail;  // Only at night
  bool is_light_off_screen_off = true;
  LightFollowReadout readout;
  std::string sun_text;   // DAY or NIGHT while the toggle is on; empty: none
  std::string kept_text;  // the warn line over the panel's bottom (the level kept); empty: none
  ui_kit::FollowChartSpec chart;
  std::function<void()> on_light = {};  // the REFERENCE LIGHT row: the picker
  std::function<void(bool)> on_light_off = {};
  std::function<void()> on_back = {};
};

// A slider's value while it moves, in place of the stored one (the readout and the chart follow it).
struct LightFollowDraft {
  std::optional<int32_t> reference_max_pct;
  std::optional<int32_t> floor_pct;
  std::optional<int32_t> ceiling_pct;
};

LightFollowView make_light_follow_view(const ScreenService& screen, const HaChoices& choices,
                                       const LightFollowDraft& draft = {});

}  // namespace display::ui
