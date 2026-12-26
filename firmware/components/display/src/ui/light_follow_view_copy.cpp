// The light follow page's view, the Brightness page's Light follow row and SCREEN's Follows light: see
// display/ui/light_follow_views.h and display/ui/screen_views.h.
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "copy/copy.h"
#include "display/model/display_brightness.h"
#include "display/ui/light_follow_views.h"
#include "display/ui/screen_views.h"
#include "home_assistant/model/entity_domains.h"

namespace display::ui {
namespace {

using copy::CopyId;
using home_assistant::HaStatus;

constexpr int32_t kReferenceMaxMinPct = 1;
constexpr int32_t kReferenceMaxMaxPct = 100;
constexpr int32_t kLightMaxPct = 100;

std::string get_text(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_text(CopyId id, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

// The unit after a number, as the copy's "{0} %" has it.
std::string get_percent_unit() { return std::string(copy::split_copy(CopyId::percent, copy::Language::en).after); }

// The chart's x for the light's level, its y for the screen's (floor..ceiling), in its frame (ui_kit/widget_specs.h).
int32_t to_chart_x(int32_t light_pct) {
  const double span = ui_kit::kFollowChartRightPx - ui_kit::kFollowChartLeftPx;
  return ui_kit::kFollowChartLeftPx + static_cast<int32_t>(std::lround(light_pct * span / kLightMaxPct));
}

int32_t to_chart_y(int32_t screen_pct, int32_t floor_pct, int32_t ceiling_pct) {
  if (ceiling_pct <= floor_pct) return ui_kit::kFollowChartCeilingYPx;
  const double span = ui_kit::kFollowChartFloorYPx - ui_kit::kFollowChartCeilingYPx;
  const double rise = static_cast<double>(screen_pct - floor_pct) * span / (ceiling_pct - floor_pct);
  return ui_kit::kFollowChartFloorYPx - static_cast<int32_t>(std::lround(rise));
}

// What the page works from: the stored values, or a slider's while it moves.
struct FollowInputs {
  RelativeBrightness relative;
  int32_t ceiling_pct = 100;
  int32_t floor_pct = 10;  // as used: never above the ceiling
  RelativeNow now;
  bool is_night = false;
  HaStatus status = HaStatus::logged_out;
};

FollowInputs make_inputs(const ScreenService& screen, const LightFollowDraft& draft) {
  FollowInputs inputs{.relative = screen.get_relative_brightness(),
                      .ceiling_pct = make_brightness_pct(draft.ceiling_pct.value_or(screen.get_brightness_pct())),
                      .now = screen.get_relative_now(),
                      .is_night = screen.is_night(),
                      .status = screen.get_ha_status()};
  if (draft.reference_max_pct) inputs.relative.strongest_pct = make_strongest_pct(*draft.reference_max_pct);
  if (draft.floor_pct) inputs.relative.least_pct = make_least_pct(*draft.floor_pct);
  inputs.floor_pct = to_used_least_pct(inputs.relative, inputs.ceiling_pct);
  return inputs;
}

LightFollowSlider make_slider(CopyId label, int32_t value, int32_t min, int32_t max) {
  return {.label = get_text(label), .value = value, .min = min, .max = max, .value_text = make_percent_text(value)};
}

// The light's side, then the screen's: the level the light gives as ScreenService counts it (to_relative_pct), from
// the inputs so a slider's value shows before it is stored.
LightFollowReadout make_readout(const FollowInputs& inputs) {
  const std::string unit = get_percent_unit();
  LightFollowReadout readout{.light_label = get_text(CopyId::follow_light),
                             .light_value = get_text(CopyId::no_value),
                             .light_unit = {},
                             .screen_label = get_text(CopyId::follow_screen),
                             .screen_value = std::to_string(inputs.ceiling_pct),
                             .screen_unit = unit,
                             .is_light_dimmed = !inputs.now.is_light_available};
  if (!inputs.now.light) return readout;  // no level yet: the brightness
  const LightReading& light = *inputs.now.light;
  if (light.level_pct == 0) {
    readout.light_value = get_text(CopyId::off);
  } else if (light.is_on_off_only) {
    readout.light_value = get_text(CopyId::ha_state_on);
  } else {
    readout.light_value = std::to_string(light.level_pct);
    readout.light_unit = unit;
  }
  if (is_off_with_light(inputs.relative, light.level_pct, inputs.is_night)) {
    readout.screen_value = get_text(CopyId::off);
    readout.screen_unit.clear();
  } else {
    readout.screen_value =
        std::to_string(to_relative_pct(inputs.relative, inputs.ceiling_pct, light.level_pct, inputs.is_night));
  }
  return readout;
}

// The level kept: Home Assistant unreachable, or the light unavailable after a level (connecting says nothing yet).
std::string make_kept_text(const FollowInputs& inputs) {
  if (inputs.status == HaStatus::unreachable) return get_text(CopyId::follow_cant_reach);
  const bool is_light_away = inputs.status == HaStatus::connected && !inputs.now.is_light_available;
  return is_light_away && inputs.now.light ? get_text(CopyId::follow_light_unavailable) : std::string();
}

ui_kit::FollowChartSpec make_chart(const FollowInputs& inputs, bool is_kept) {
  const int32_t max_x = to_chart_x(inputs.relative.strongest_pct);
  ui_kit::FollowChartSpec chart{
      .line = {{ui_kit::kFollowChartLeftPx, ui_kit::kFollowChartFloorYPx},
               {max_x, ui_kit::kFollowChartCeilingYPx},
               {ui_kit::kFollowChartRightPx, ui_kit::kFollowChartCeilingYPx}},
      .max_x = max_x,
      .dot = std::nullopt,
      .ceiling_text = std::to_string(inputs.ceiling_pct),
      .floor_text = std::to_string(inputs.floor_pct),
      .zero_text = "0",
      .max_text = format_text(CopyId::follow_max, std::to_string(inputs.relative.strongest_pct)),
      .shows_x_labels = !is_kept};
  // The dot at the readout's two numbers (the rounded screen level, so up to 2 px off the line); none while off.
  if (inputs.now.light && inputs.now.light->level_pct > 0) {
    const int32_t light_pct = inputs.now.light->level_pct;
    const int32_t screen_pct = to_relative_pct(inputs.relative, inputs.ceiling_pct, light_pct, inputs.is_night);
    chart.dot = ui_kit::FollowChartPoint{to_chart_x(light_pct),
                                         to_chart_y(screen_pct, inputs.floor_pct, inputs.ceiling_pct)};
  }
  return chart;
}

}  // namespace

bool is_following_light(const ScreenService& screen) {
  return screen.has_reference_light() && screen.get_ha_status() != HaStatus::logged_out;
}

std::string make_brightness_row_text(const ScreenService& screen) {
  return is_following_light(screen) ? get_text(CopyId::follows_light) : make_percent_text(screen.get_brightness_pct());
}

home_assistant::PickerSpec make_reference_light_picker_spec() {
  return {.title = get_text(CopyId::reference_light),
          .domains = home_assistant::kLightDomains,
          .has_player_state_filter = false,
          .pinned_label = get_text(CopyId::picker_none),
          .keep = {},
          .shows_states = true};
}

BrightnessView make_brightness_view(const ScreenService& screen, const HaChoices& choices) {
  const bool is_logged_in = screen.get_ha_status() != HaStatus::logged_out;
  return {.title = get_text(CopyId::brightness),
          .back = get_text(CopyId::back),
          .level_label = get_text(is_following_light(screen) ? CopyId::screen_ceiling : CopyId::brightness_level),
          .level_pct = screen.get_brightness_pct(),
          .unit = get_text(CopyId::unit_percent),
          .min_pct = kDisplayBrightnessMinPct,
          .max_pct = kDisplayBrightnessMaxPct,
          .min_text = std::to_string(kDisplayBrightnessMinPct),
          .max_text = std::to_string(kDisplayBrightnessMaxPct),
          .has_light_follow = is_logged_in,
          .light_follow_label = get_text(CopyId::light_follow),
          .light_follow_value = choices.light ? std::string(choices.light->name) : get_text(CopyId::off)};
}

LightFollowView make_light_follow_view(const ScreenService& screen, const HaChoices& choices,
                                       const LightFollowDraft& draft) {
  const FollowInputs inputs = make_inputs(screen, draft);
  LightFollowView view{
      .title = get_text(CopyId::light_follow),
      .back = get_text(CopyId::back),
      .light_label = get_text(CopyId::reference_light),
      .light_name = choices.light ? std::string(choices.light->name) : get_text(CopyId::picker_none),
      .is_dimmable = !(inputs.now.light && inputs.now.light->is_on_off_only),
      .reference_max = make_slider(CopyId::reference_max, inputs.relative.strongest_pct, kReferenceMaxMinPct,
                                   kReferenceMaxMaxPct),
      .floor = make_slider(CopyId::screen_floor, inputs.floor_pct, kDisplayBrightnessMinPct, kDisplayBrightnessMaxPct),
      .ceiling =
          make_slider(CopyId::screen_ceiling, inputs.ceiling_pct, kDisplayBrightnessMinPct, kDisplayBrightnessMaxPct),
      .light_off_label = get_text(CopyId::light_off_screen_off),
      .light_off_detail = get_text(CopyId::only_at_night),
      .is_light_off_screen_off = inputs.relative.off_choice == LightOffChoice::screen_off,
      .readout = make_readout(inputs)};
  if (inputs.status == HaStatus::logged_out) {
    view.state = LightFollowState::logged_out;
    view.notes = {{get_text(CopyId::picker_log_in_first), true},
                  {format_text(CopyId::follow_stays_at, std::to_string(screen.get_brightness_pct())), false}};
  } else if (!choices.light) {
    view.state = LightFollowState::no_light;
    view.notes = {{get_text(CopyId::follow_pick_light), false}};
  } else {
    view.state = LightFollowState::following;
  }
  view.kept_text = make_kept_text(inputs);
  if (view.kept_text.empty() && view.is_light_off_screen_off) {
    view.sun_text = get_text(inputs.is_night ? CopyId::follow_night : CopyId::follow_day);
  }
  view.chart = make_chart(inputs, !view.kept_text.empty());
  return view;
}

}  // namespace display::ui
