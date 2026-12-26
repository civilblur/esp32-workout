// The light follow page's words, readout and chart (display/ui/light_follow_views.h), the Brightness page's Light
// follow row and SCREEN's Follows light (display/ui/screen_views.h): LightFollow.dc.html, ScreenBrightness.dc.html and
// Settings.dc.html, every word from the copy table.
#include <doctest/doctest.h>

#include <cctype>
#include <string>
#include <string_view>

#include "display/screen_test_support.h"
#include "display/ui/light_follow_views.h"
#include "display/ui/screen_views.h"
#include "home_assistant/model/entity_domains.h"

using display::ui::LightFollowState;
using display::ui::LightFollowView;
using screen_test::kLightId;
using screen_test::make_option;
using screen_test::report_light;
using screen_test::report_light_state;
using screen_test::report_sun;
using screen_test::ScreenFixture;
using ui_kit::FollowChartPoint;

namespace {

const display::HaChoices kLivingRoom{.presence = {}, .light = make_option(kLightId, "Living room lights")};

// The readout as the page lays it out on one line, the labels upper case (Role::label), the drawn arrow as →.
std::string to_line(const display::ui::LightFollowReadout& readout) {
  const auto upper = [](std::string text) {
    for (char& letter : text) letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    return text;
  };
  const auto side = [&upper](const std::string& label, const std::string& value, const std::string& unit) {
    return upper(label) + " " + value + (unit.empty() ? "" : " " + unit);
  };
  return side(readout.light_label, readout.light_value, readout.light_unit) + " → " +
         side(readout.screen_label, readout.screen_value, readout.screen_unit);
}

// The mockup's numbers: brightness 100, screen floor 15, reference max 70, by day, the light at 89 of 255 (35 %).
void start_following(ScreenFixture& f) {
  f.service.start();
  f.service.write_screen_floor_pct(15);
  f.service.set_watched({.presence = {}, .light = kLivingRoom.light, .reference_max_pct = 70});
  report_sun(f, "above_horizon");
  report_light(f, 89);
}

// A light that can only be on or off, on.
void report_on_off_light(ScreenFixture& f, bool is_on) {
  home_assistant::EntityState entity{.entity_id = std::pmr::string{kLightId},
                                     .state = std::pmr::string{is_on ? "on" : "off"},
                                     .attributes = {}};
  entity.attributes.emplace("supported_color_modes", "[\"onoff\"]");
  f.ha.emit(entity);
}

}  // namespace

TEST_CASE("light follow readout: light 35, max 70, floor 15, brightness 100 gives SCREEN 60 % (ruling R6)") {
  ScreenFixture f;
  start_following(f);
  const LightFollowView view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(view.state == LightFollowState::following);
  CHECK(to_line(view.readout) == "LIGHT 35 % → SCREEN 60 %");  // 15 + 35 / 70 × 85 = 57.5, to the nearest 5 %
  CHECK(view.readout.light_label == "Light");
  CHECK(view.readout.screen_label == "Screen");
  CHECK_FALSE(view.readout.is_light_dimmed);
  CHECK(f.service.get_relative_now().screen_pct == 60);  // what the screen shows: the same number
  // The mockup's chart: x 36 + 35 × 1.28 = 81, y 64 − 45 / 85 × 56 = 34.
  REQUIRE(view.chart.dot.has_value());
  CHECK(*view.chart.dot == FollowChartPoint{81, 34});
  CHECK(view.chart.line == std::vector<FollowChartPoint>{{36, 64}, {126, 8}, {164, 8}});
  CHECK(view.chart.max_x == 126);
  CHECK(view.chart.ceiling_text == "100");
  CHECK(view.chart.floor_text == "15");
  CHECK(view.chart.zero_text == "0");
  CHECK(view.chart.max_text == "Max 70");
  CHECK(view.chart.shows_x_labels);
  CHECK(view.sun_text == "Day");
  CHECK(view.kept_text.empty());
}

TEST_CASE("light follow page: its rows, sliders and toggle") {
  ScreenFixture f;
  start_following(f);
  const LightFollowView view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(view.title == "Light follow");
  CHECK(view.back == "Back");
  CHECK(view.light_label == "Reference light");
  CHECK(view.light_name == "Living room lights");
  CHECK(view.notes.empty());
  CHECK(view.is_dimmable);
  CHECK(view.reference_max.label == "Reference max");
  CHECK(view.reference_max.value == 70);
  CHECK(view.reference_max.min == 1);
  CHECK(view.reference_max.max == 100);
  CHECK(view.reference_max.value_text == "70 %");
  CHECK(view.floor.label == "Screen floor");
  CHECK(view.floor.value == 15);
  CHECK(view.floor.min == 10);
  CHECK(view.floor.max == 100);
  CHECK(view.floor.value_text == "15 %");
  CHECK(view.ceiling.label == "Screen ceiling");
  CHECK(view.ceiling.value == 100);
  CHECK(view.ceiling.value_text == "100 %");
  CHECK(view.light_off_label == "Screen off when the light is off");
  CHECK(view.light_off_detail == "Only at night");
  CHECK(view.is_light_off_screen_off);
}

TEST_CASE("light follow readout: the light above the max, off at night, off by day") {
  ScreenFixture f;
  start_following(f);
  report_light(f, 255);
  LightFollowView view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(to_line(view.readout) == "LIGHT 100 % → SCREEN 100 %");
  REQUIRE(view.chart.dot.has_value());
  CHECK(*view.chart.dot == FollowChartPoint{164, 8});

  report_sun(f, "below_horizon");
  report_light(f, 0);
  view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(to_line(view.readout) == "LIGHT Off → SCREEN Off");  // kept off: lit only by a wake
  CHECK_FALSE(view.chart.dot.has_value());
  CHECK(view.sun_text == "Night");

  f.service.write_light_off_screen_off(false);  // the toggle off: the floor
  view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(to_line(view.readout) == "LIGHT Off → SCREEN 15 %");
  CHECK_FALSE(view.is_light_off_screen_off);
  CHECK(view.sun_text.empty());  // DAY / NIGHT only while the toggle is on

  f.service.write_light_off_screen_off(true);
  report_sun(f, "above_horizon");
  view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(to_line(view.readout) == "LIGHT Off → SCREEN 100 %");
  CHECK_FALSE(view.chart.dot.has_value());
  CHECK(view.sun_text == "Day");
}

TEST_CASE("light follow readout: unavailable and unreachable keep the last values, dimmed, with one warn line") {
  ScreenFixture f;
  start_following(f);
  report_light_state(f, "unavailable");
  LightFollowView view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(to_line(view.readout) == "LIGHT 35 % → SCREEN 60 %");
  CHECK(view.readout.is_light_dimmed);
  CHECK(view.kept_text == "Light unavailable. The last level is kept.");
  CHECK(view.sun_text.empty());           // the kept line takes its place
  CHECK_FALSE(view.chart.shows_x_labels);  // and the chart's 0 and MAX
  CHECK(view.chart.dot.has_value());

  report_light(f, 89);
  f.ha.status = home_assistant::HaStatus::unreachable;
  view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(to_line(view.readout) == "LIGHT 35 % → SCREEN 60 %");
  CHECK(view.readout.is_light_dimmed);
  CHECK(view.kept_text == "Can't reach Home Assistant. The last level is kept.");
}

TEST_CASE("light follow readout: no level yet, and a light that can only be on or off") {
  ScreenFixture f;
  f.service.start();
  f.service.set_watched(kLivingRoom);
  LightFollowView view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(to_line(view.readout) == "LIGHT – → SCREEN 100 %");
  CHECK_FALSE(view.chart.dot.has_value());
  CHECK(view.kept_text.empty());

  report_on_off_light(f, true);
  view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK_FALSE(view.is_dimmable);  // no REFERENCE MAX, no chart
  CHECK(to_line(view.readout) == "LIGHT On → SCREEN 100 %");
}

TEST_CASE("light follow page without a light, and logged out") {
  ScreenFixture f;
  f.service.start();
  f.service.write_brightness_pct(75);
  LightFollowView view = display::ui::make_light_follow_view(f.service, {});
  CHECK(view.state == LightFollowState::no_light);
  CHECK(view.light_name == "None");
  REQUIRE(view.notes.size() == 1);
  CHECK(view.notes[0].text == "Pick a light and the screen dims with it.");
  CHECK_FALSE(view.notes[0].is_warn);

  f.service.set_watched(kLivingRoom);
  f.ha.status = home_assistant::HaStatus::logged_out;
  view = display::ui::make_light_follow_view(f.service, kLivingRoom);
  CHECK(view.state == LightFollowState::logged_out);
  CHECK(view.light_name == "Living room lights");  // the choice is kept
  REQUIRE(view.notes.size() == 2);
  CHECK(view.notes[0].text == "Log in to Home Assistant first");
  CHECK(view.notes[0].is_warn);
  CHECK(view.notes[1].text == "The screen stays at 75 %.");
  CHECK_FALSE(view.notes[1].is_warn);
}

TEST_CASE("light follow: a slider's value while it moves") {
  ScreenFixture f;
  start_following(f);
  LightFollowView view = display::ui::make_light_follow_view(f.service, kLivingRoom, {.reference_max_pct = 35});
  CHECK(view.reference_max.value == 35);
  CHECK(view.reference_max.value_text == "35 %");
  CHECK(to_line(view.readout) == "LIGHT 35 % → SCREEN 100 %");
  CHECK(view.chart.max_text == "Max 35");

  view = display::ui::make_light_follow_view(f.service, kLivingRoom, {.ceiling_pct = 60});
  CHECK(view.ceiling.value_text == "60 %");
  CHECK(view.chart.ceiling_text == "60");  // the chart's top is the ceiling
  CHECK(to_line(view.readout) == "LIGHT 35 % → SCREEN 40 %");  // 15 + 0.5 × 45 = 37.5

  view = display::ui::make_light_follow_view(f.service, kLivingRoom, {.floor_pct = 80, .ceiling_pct = 60});
  CHECK(view.floor.value == 60);  // a floor above the ceiling shows (and counts as) the ceiling
  CHECK(view.floor.value_text == "60 %");
}

TEST_CASE("the reference light's picker: lights, their states, None pinned first") {
  const home_assistant::PickerSpec spec = display::ui::make_reference_light_picker_spec();
  CHECK(spec.title == "Reference light");
  REQUIRE(spec.domains.size() == 1);
  CHECK(spec.domains[0] == home_assistant::kLightDomains[0]);
  CHECK(spec.pinned_label == "None");
  CHECK(spec.shows_states);
  CHECK_FALSE(spec.has_player_state_filter);
}

TEST_CASE("SCREEN's Brightness row: the percent, or Follows light while light follow is on") {
  ScreenFixture f;
  f.service.start();
  f.service.write_brightness_pct(75);
  CHECK(display::ui::make_brightness_row_text(f.service) == "75 %");
  f.service.set_watched(kLivingRoom);
  CHECK(display::ui::make_brightness_row_text(f.service) == "Follows light");
  CHECK(display::ui::make_screen_rows(f.service).brightness == "Follows light");
  f.ha.status = home_assistant::HaStatus::unreachable;  // the last level kept: still following
  CHECK(display::ui::make_brightness_row_text(f.service) == "Follows light");
  f.ha.status = home_assistant::HaStatus::logged_out;  // light follow stops (ruling R3)
  CHECK(display::ui::make_brightness_row_text(f.service) == "75 %");
}

TEST_CASE("the Brightness page's Light follow row: hidden logged out, Off, or the light's name") {
  ScreenFixture f;
  f.service.start();
  f.ha.status = home_assistant::HaStatus::logged_out;
  display::ui::BrightnessView view = display::ui::make_brightness_view(f.service, {});
  CHECK_FALSE(view.has_light_follow);
  CHECK(view.level_label == "Level");

  f.ha.status = home_assistant::HaStatus::connected;
  view = display::ui::make_brightness_view(f.service, {});
  CHECK(view.has_light_follow);
  CHECK(view.light_follow_label == "Light follow");
  CHECK(view.light_follow_value == "Off");
  CHECK(view.level_label == "Level");

  f.service.set_watched(kLivingRoom);
  view = display::ui::make_brightness_view(f.service, kLivingRoom);
  CHECK(view.light_follow_value == "Living room lights");
  CHECK(view.level_label == "Screen ceiling");  // the number is the ceiling, not the level now

  f.ha.status = home_assistant::HaStatus::unreachable;  // logged in: the row stays
  view = display::ui::make_brightness_view(f.service, kLivingRoom);
  CHECK(view.has_light_follow);
}
