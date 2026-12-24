// The real app (app::start_app) on the demo radio and clock:
//   app   a saved network ("Hemma") joins, the setup is done, and the app ends on the frame: the clock "09:41" in the
//         status bar, an empty HOME content area, the five tabs with HOME selected. Then (check_app_tabs) the finger
//         taps each tab by its label, ends on HOME again, and the screen is checked for clipped text.
#include <string>
#include <vector>

#include <cstdlib>

#include "app/find_label.h"
#include "app_shell/frame.h"
#include "copy/copy.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

// The colour the screen draws at (x, y), as the panel's RGB565 keeps it.
lv_color_t pixel_at(lv_obj_t* screen, int32_t x, int32_t y) {
  lv_draw_buf_t* snapshot = lv_snapshot_take(screen, LV_COLOR_FORMAT_RGB565);
  lv_color_t result{};
  if (snapshot != nullptr) {
    const auto* row = reinterpret_cast<const uint16_t*>(snapshot->data + static_cast<size_t>(y) * snapshot->header.stride);
    const uint16_t pixel = row[x];
    result = lv_color_make(static_cast<uint8_t>(((pixel >> 11) & 0x1F) * 255 / 31),
                           static_cast<uint8_t>(((pixel >> 5) & 0x3F) * 255 / 63),
                           static_cast<uint8_t>((pixel & 0x1F) * 255 / 31));
    lv_draw_buf_destroy(snapshot);
  }
  return result;
}

bool is_same_on_panel(lv_color_t a, lv_color_t b) {
  return (a.red >> 3) == (b.red >> 3) && (a.green >> 2) == (b.green >> 2) && (a.blue >> 3) == (b.blue >> 3);
}

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("app: " + what);
}

// The status bar is 32 px tall (its line included), the clock starts at x 20, the status word ends at x 460; each tab
// draws its own top edge: 2 px of the accent on the selected one, 1 px of the separator on the others.
void check_frame_look() {
  lv_obj_t* screen = lv_screen_active();
  lv_obj_t* bar = lv_obj_get_child(screen, 0);
  lv_area_t bar_area, clock_area, word_area;
  lv_obj_get_coords(bar, &bar_area);
  expect(lv_area_get_height(&bar_area) == 32, "the status bar is " + std::to_string(lv_area_get_height(&bar_area)) + " px tall, not 32");
  expect(lv_obj_get_child_count(bar) == 2, "the status bar does not hold the clock and the status word");
  if (lv_obj_get_child_count(bar) != 2) return;
  lv_obj_get_coords(lv_obj_get_child(bar, 0), &clock_area);
  lv_obj_get_coords(lv_obj_get_child(bar, 1), &word_area);
  expect(clock_area.x1 == 20, "the clock starts at x " + std::to_string(clock_area.x1) + ", not 20");
  expect(std::abs(word_area.x2 - 459) <= 1, "the status word ends at x " + std::to_string(word_area.x2) + ", not 459");
  expect(app::find_label_centre("NOT PAIRED").has_value(), "the status bar shows no NOT PAIRED");
  expect(is_same_on_panel(pixel_at(screen, 240, bar_area.y2), ui_kit::kColorSeparator),
         "no separator line under the status bar");

  lv_obj_t* tab_bar = lv_obj_get_child(screen, 2);
  for (uint32_t index = 0; index < lv_obj_get_child_count(tab_bar); ++index) {
    lv_area_t tab;
    lv_obj_get_coords(lv_obj_get_child(tab_bar, static_cast<int32_t>(index)), &tab);
    const bool is_selected = index == 0;
    const int32_t x = tab.x1 + 4;
    const int32_t edge = is_selected ? 2 : 1;
    const lv_color_t want = is_selected ? ui_kit::kColorAccent : ui_kit::kColorSeparator;
    for (int32_t row = 0; row < edge; ++row) {
      expect(is_same_on_panel(pixel_at(screen, x, tab.y1 + row), want),
             "tab " + std::to_string(index) + " top edge row " + std::to_string(row) + " is not the " +
                 (is_selected ? "accent" : "separator"));
    }
    // The label is whole: its box is as wide as its text (with the tracking) and inside the tab.
    lv_obj_t* label = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(tab_bar, static_cast<int32_t>(index)), -1), 0);
    lv_area_t label_area;
    lv_obj_get_coords(label, &label_area);
    const std::string shown = lv_label_get_text(label);
    expect(label_area.x1 >= tab.x1 && label_area.x2 <= tab.x2 && lv_area_get_width(&label_area) >= ui_kit::text_width(ui_kit::Role::label, shown),
           "tab " + std::to_string(index) + " label '" + shown + "' is cut");
    expect(!is_same_on_panel(pixel_at(screen, x, tab.y1 + edge), want),
           "tab " + std::to_string(index) + " top edge is thicker than " + std::to_string(edge) + " px");
  }
}

// An update with another clock text builds no screen.
void check_update_in_place() {
  lv_obj_t* content = lv_obj_get_child(lv_screen_active(), 1);
  const uint32_t before = ui_kit::count_screens_made();
  app_shell::update_frame(content, {.clock_text = "09:42", .selected_tab = app_shell::AppTab::home});
  expect(ui_kit::count_screens_made() == before, "update_frame built a screen");
  expect(app::find_label_centre("09:42").has_value(), "update_frame did not change the clock");
}

// Whether the panel draws `want` at (x, y), compared in its 5-6-5 bits.
bool is_pixel(int32_t x, int32_t y, lv_color_t want) {
  const auto pixel = read_sim_pixel(x, y);
  if (!pixel) return false;
  const uint32_t red = (*pixel >> 16) & 0xFF, green = (*pixel >> 8) & 0xFF, blue = *pixel & 0xFF;
  return static_cast<uint16_t>(((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3)) == lv_color_to_u16(want);
}

// The palette is the run's (SIM_LIGHT=1: light): the content's background and the status bar's line.
void check_palette() {
  // Right of HOME's heat map.
  expect(is_pixel(400, 200, ui_kit::kColorBackground), "(400, 200) is not the background");
  expect(is_pixel(240, 31, ui_kit::kColorSeparator), "(240, 31) is not the separator");
  if (ui_kit::get_appearance() == ui_kit::Appearance::light) {
    expect(is_pixel(400, 200, lv_color_hex(0xFFFFFF)), "(400, 200) is not #FFFFFF in light");
    expect(is_pixel(240, 31, lv_color_hex(0x80CEDF)), "(240, 31) is not #80CEDF in light");
  }
}

void open_app() {
  start_sim_app({});
  advance_sim_app(1'000);
  lv_obj_update_layout(lv_screen_active());
  if (!app::find_label_centre("09:41")) set_sim_scenario_failed("app: the status bar shows no clock 09:41");
  check_tab_layout("home layout");
  check_frame_look();
  check_palette();
  check_update_in_place();
  check_app_tabs();
}

}  // namespace

void add_sim_scenarios_app(std::vector<SimScenario>& scenarios) { add_sim_scenario(scenarios, "app", open_app); }

}  // namespace sim
