// The boot screen (ui_kit/ui/boot_screen.h, GLOSSARY "Boot screen"), the first thing on the panel until the app starts:
//   start_up   the start path the device takes up to its boot screen (start_sim_app shows it as app_main does): the
//              status line's heading is the one the boot log prints (ui_kit::boot_heading_text(), "SIBYL SYSTEM OS
//              V<x.y.z>"; V0.0.0 in the simulator when no device build has written tools/boot_version.py's header),
//              one 16 px label line as wide as that text, at x 20, centred in the 32 px bar (y 8 to 23); the clock
//              "--:--" ends at x 459 with room between them; the reticle box is 232 px at 20, 56 (Boot.dc.html);
//              the lines type
//   start_up.handover   the same start with nothing saved, then start_app: NOT SET UP on the boot screen, then the
//              boot screen is gone and the first setup screen (the Wi-Fi list) is up
#include <regex>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "copy/copy.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "src/widgets/span/lv_span_private.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/roles.h"
#include "ui_kit/ui/boot_screen.h"

namespace sim {

// The object ui_kit tagged with layout_key under obj, or nullptr (the boot scenarios use it too).
lv_obj_t* find_keyed(lv_obj_t* obj, std::string_view layout_key) {
  const ui_kit::tags::Tag* tag = ui_kit::tags::get_tag(obj);
  if (tag != nullptr && tag->layout_key == layout_key) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_keyed(lv_obj_get_child(obj, static_cast<int32_t>(index)), layout_key)) return found;
  }
  return nullptr;
}

namespace {

constexpr int32_t kStatusBarPx = 32;
constexpr int32_t kMarginPx = 20;

// The words a text_line shows: its spans joined.
std::string read_line_text(lv_obj_t* line) {
  std::string joined;
  for (uint32_t index = 0; index < lv_spangroup_get_span_count(line); ++index) {
    joined += lv_spangroup_get_child(line, static_cast<int32_t>(index))->txt;
  }
  return joined;
}

void fail(const std::string& reason) { set_sim_scenario_failed("start_up: " + reason); }

// The label under obj that shows text, or nullptr.
lv_obj_t* find_label_with(lv_obj_t* obj, std::string_view text) {
  if (lv_obj_check_type(obj, &lv_label_class) && text == lv_label_get_text(obj)) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_label_with(lv_obj_get_child(obj, static_cast<int32_t>(index)), text)) return found;
  }
  return nullptr;
}

// The heading as shown: the boot log's text, placed as the mockup places it.
void check_heading() {
  lv_obj_t* screen = lv_screen_active();
  lv_obj_update_layout(screen);
  lv_obj_t* heading = find_keyed(screen, "boot_heading");
  if (heading == nullptr) return fail("no boot heading on the screen");
  const std::string shown = read_line_text(heading);
  static const std::regex kHeading{R"(^SIBYL SYSTEM OS V\d+\.\d+\.\d+$)"};
  if (!std::regex_match(shown, kHeading)) fail("the heading is '" + shown + "', not SIBYL SYSTEM OS V<x.y.z>");
  if (shown != ui_kit::boot_heading_text()) {
    fail("the heading shows '" + shown + "', the boot log prints '" + ui_kit::boot_heading_text() + "'");
  }
  lv_area_t area;
  lv_obj_get_coords(heading, &area);
  const int32_t box = ui_kit::line_box(ui_kit::Role::label);
  if (lv_area_get_height(&area) != box) fail("the heading is not one " + std::to_string(box) + " px line");
  if (area.x1 != kMarginPx) fail("the heading starts at x " + std::to_string(area.x1) + ", not 20");
  if (area.y1 != (kStatusBarPx - box) / 2) {
    fail("the heading is not centred in the 32 px bar (y " + std::to_string(area.y1) + ")");
  }
  // Its real width (the shown version's), and the clock at the right margin with room between them.
  const int32_t width = lv_area_get_width(&area);
  const int32_t text_width = ui_kit::text_width(ui_kit::Role::label, shown);
  if (std::abs(width - text_width) > 1) {
    fail("the heading is " + std::to_string(width) + " px wide, its text " + std::to_string(text_width));
  }
  lv_obj_t* clock_label = find_label_with(screen, "--:--");
  if (clock_label == nullptr) return fail("no clock '--:--' in the status bar");
  lv_area_t clock_area;
  lv_obj_get_coords(clock_label, &clock_area);
  if (clock_area.x2 != 480 - kMarginPx - 1) fail("the clock ends at x " + std::to_string(clock_area.x2) + ", not 459");
  if (clock_area.x1 - area.x2 < 16) fail("the heading runs into the clock");
  lv_obj_t* reticle = find_keyed(screen, "boot_reticle");
  if (reticle == nullptr) return fail("no reticle");
  lv_area_t reticle_area;
  lv_obj_get_coords(reticle, &reticle_area);
  if (reticle_area.x1 != 20 || reticle_area.y1 != 56 || lv_area_get_width(&reticle_area) != 232 ||
      lv_area_get_height(&reticle_area) != 232) {
    fail("the reticle is not 232 px at 20, 56");
  }
}

// The start path the device takes: the panel comes up, app_main shows the boot screen, start_app follows.
void open_boot() {
  start_sim_app({.stops_at_boot_screen = true});
  check_heading();
  if (!ui_kit::is_boot_screen_moving(lv_screen_active())) fail("the boot screen does not move (the lines type)");
}

// NOT SET UP, then start_app's first setup screen replaces the boot screen: the heading is gone, the list is up.
void open_handover() {
  start_sim_app({.has_saved_network = false, .settle_ms = 0});
  run_sim_frames(1'200);
  if (!app::find_label_centre(std::string(copy::get_copy(copy::CopyId::boot_not_set_up, copy::Language::en)))) {
    fail("handover: the boot screen does not say NOT SET UP");
  }
  advance_sim_app(3'000);
  if (find_keyed(lv_screen_active(), "boot_heading") != nullptr) fail("handover: the boot screen is still up");
  if (!app::find_label_centre(std::string(copy::get_copy(copy::CopyId::wifi_choose, copy::Language::en)))) {
    fail("handover: the app's first screen (the Wi-Fi list) is not up");
  }
}

}  // namespace

void add_sim_scenarios_start_up(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "start_up", open_boot);
  add_sim_scenario(scenarios, "start_up.handover", open_handover);
}

}  // namespace sim
