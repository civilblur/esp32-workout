// STATS (history/ui/stats_screen.h) in the real app on the demo journal (Thursday 24 December, 09:41):
//   stats            the exercise view over 12 weeks: the next routine's first exercise, its figures and point chart
//   stats.picker     the exercise layer; a tap picks another
//   stats.muscles    the twelve muscle groups: last week against the 12-week average
//   stats.empty      nothing logged
//   stats.all        a year of history: monthly points, no reps labels
//   stats.remembers  the view, the range and the exercise are kept across tabs and a restart
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("stats: " + what);
}

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }
void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }

void settle() {
  advance_sim_app(20);
  lv_obj_update_layout(lv_screen_active());
}

void tap(std::string_view text) {
  tap_sim_text(text);
  settle();
}

lv_obj_t* get_child(lv_obj_t* obj, int32_t index) { return lv_obj_get_child(obj, index); }

// The exercise view's picker (the head's first item) and the name it shows.
lv_obj_t* get_picker() { return get_child(get_child(get_child(get_child(lv_screen_active(), 1), 0), 1), 0); }
std::string get_picked_name() { return lv_label_get_text(get_child(get_picker(), 0)); }

// Opens the exercise layer with a tap on the shown name.
void open_layer_of_exercises() {
  const std::string name = get_picked_name();
  tap(name);
}

// The layer's list of exercises.
lv_obj_t* get_layer_list() { return get_child(get_child(get_child(get_child(lv_screen_active(), -1), 0), 1), 0); }

bool has_label(lv_obj_t* obj, std::string_view words) {
  if (lv_obj_check_type(obj, &lv_label_class)) return words == lv_label_get_text(obj);
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (has_label(lv_obj_get_child(obj, static_cast<int32_t>(index)), words)) return true;
  }
  return false;
}

// The layer's own rows: one holds name, and it is the checked one.
void expect_checked_in_layer(std::string_view name) {
  lv_obj_t* list = get_layer_list();
  int32_t found = 0;
  for (uint32_t index = 0; index < lv_obj_get_child_count(list); ++index) {
    lv_obj_t* row = get_child(list, static_cast<int32_t>(index));
    if (!has_label(row, name)) continue;
    ++found;
    expect(lv_obj_get_style_text_opa(get_child(row, -1), LV_PART_MAIN) != LV_OPA_TRANSP,
           "the shown exercise's row is not checked");
  }
  expect(found == 1, "the layer lists the shown exercise " + std::to_string(found) + " times");
}

// The layer's row of the exercise, scrolled into sight, then tapped.
void pick_exercise(std::string_view name) {
  lv_obj_t* list = get_layer_list();
  for (uint32_t index = 0; index < lv_obj_get_child_count(list); ++index) {
    lv_obj_scroll_to_view_recursive(get_child(list, static_cast<int32_t>(index)), LV_ANIM_OFF);
    settle();
    if (is_shown(name)) break;
  }
  tap(name);
}

void open_tab(const AppStart& start) {
  start_sim_app(start);
  tap("STATS");
}

// The content's one column: the switches, then the view's blocks.
lv_obj_t* get_column() { return get_child(get_child(lv_screen_active(), 1), 0); }
int32_t count_blocks() { return static_cast<int32_t>(lv_obj_get_child_count(get_column())); }

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

// The exercise view's blocks: switches, head, chart, legend.
lv_obj_t* get_chart() { return get_child(get_column(), 2); }

void check_tab(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout(what);
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

// The words the chart shows.
int32_t count_shown_words(lv_obj_t* chart) {
  int32_t count = 0;
  for (uint32_t index = 0; index < lv_obj_get_child_count(chart); ++index) {
    count += lv_obj_has_flag(get_child(chart, static_cast<int32_t>(index)), LV_OBJ_FLAG_HIDDEN) ? 0 : 1;
  }
  return count;
}

bool is_drawn_in(int32_t x, int32_t y, lv_color_t color) {
  const std::optional<uint32_t> pixel = read_sim_pixel(x, y);
  if (!pixel) return false;
  const lv_color_t drawn = lv_color_hex(*pixel);
  return lv_color_to_u16(drawn) == lv_color_to_u16(color);
}

// Every point inside the chart's box, drawn: filled in the accent (a new best) or open in the background.
void check_points(size_t expected_least, bool has_open) {
  lv_obj_t* chart = get_chart();
  const lv_area_t box = get_area(chart);
  const std::vector<lv_area_t> points = ui_kit::get_point_chart_points(chart);
  expect(points.size() >= expected_least, "only " + std::to_string(points.size()) + " points");
  int32_t marked = 0;
  int32_t open = 0;
  for (const lv_area_t& point : points) {
    expect(point.x1 >= box.x1 && point.x2 <= box.x2 && point.y1 >= box.y1 && point.y2 <= box.y2,
           "a point outside the chart");
    const int32_t x = point.x1 + 4;
    const int32_t y = point.y1 + 4;
    marked += is_drawn_in(x, y, ui_kit::kColorAccent) ? 1 : 0;
    open += is_drawn_in(x, y, ui_kit::kColorBackground) ? 1 : 0;
  }
  expect(marked > 0, "no point is filled in the accent");
  expect(!has_open || open > 0, "no point is open");
  expect(marked + open == static_cast<int32_t>(points.size()), "a point is not drawn");
}

void open_stats() {
  open_tab({});
  for (const char* text : {"EXERCISE", "MUSCLES", "4W", "12W", "1Y", "All", "Sessions", "Top set", "Change",
                           "Reps above each set", "New best", "Nov", "Dec"}) {
    expect_text(text);
  }
  if (has_sim_failure()) return;
  expect(count_blocks() == 4, "not switches, head, chart and legend");
  if (has_sim_failure()) return;
  // The name and the figures share one row, the figures ending at the right margin.
  lv_obj_t* head = get_child(get_column(), 1);
  const lv_area_t picker = get_area(get_picker());
  const lv_area_t figures = get_area(get_child(head, 1));
  expect(picker.x1 == 20 && figures.x2 == 459 && picker.x2 < figures.x1, "the name and the figures are not side by side");
  expect(picker.y1 <= figures.y1 && picker.y2 >= figures.y2, "the figures are not beside the name");
  expect(lv_area_get_height(&picker) >= 48, "the name is under 48 px to touch");
  const lv_area_t chart = get_area(get_chart());
  expect(lv_area_get_height(&chart) >= 228, "the chart is only " + std::to_string(lv_area_get_height(&chart)) + " px");
  check_points(3, true);
  // The two switches keep apart, on one row.
  const lv_area_t views = get_area(get_child(get_child(get_column(), 0), 0));
  const lv_area_t ranges = get_area(get_child(get_child(get_column(), 0), 1));
  expect(views.x1 == 20 && ranges.x2 == 459, "the switches are not at the screen's margins");
  expect(ranges.x1 - views.x2 > 12 && views.y1 == ranges.y1 && views.y2 == ranges.y2, "the switches run together");
  check_tab("stats");
}

void open_picker() {
  open_tab({});
  const std::string first = get_picked_name();
  open_layer_of_exercises();
  expect_checked_in_layer(first);
  if (has_sim_failure()) return;
  pick_exercise("Standing calf raises");
  const std::string picked = get_picked_name();
  expect(picked != first, "the pick did not change the exercise");
  expect(picked.starts_with("Standing calf"), "the picked exercise does not show: " + picked);
  check_tab("stats.picker");
  open_layer_of_exercises();  // for the screenshot
  expect_checked_in_layer(picked);
}

void open_muscles() {
  open_tab({});
  tap("MUSCLES");
  for (const char* text : {"Sets", "Main", "Helping", "Last", "Avg", "Chest", "Abs / core", "Traps"}) {
    expect_text(text);
  }
  expect(!is_shown("Sessions"), "the exercise view is still there");
  if (has_sim_failure()) return;
  lv_obj_t* rows = get_child(get_child(get_column(), 1), 1);
  expect(lv_obj_get_child_count(rows) == 12, "not twelve rows");
  if (has_sim_failure()) return;
  const lv_area_t first_bar = get_area(get_child(get_child(rows, 0), 1));
  for (uint32_t index = 0; index < 12; ++index) {
    lv_obj_t* row = get_child(rows, static_cast<int32_t>(index));
    const lv_area_t area = get_area(row);
    expect(lv_area_get_height(&area) == 24, "a row is not 24 px");
    const lv_area_t bar = get_area(get_child(row, 1));
    expect(bar.x1 == first_bar.x1 && bar.x2 == first_bar.x2, "the bars do not share their edges");
    lv_obj_t* last = get_child(row, 2);
    lv_obj_t* average = get_child(row, 3);
    expect(get_area(average).x2 == 459, "AVG does not end at x 459");
    expect(get_area(last).x2 == 459 - 48, "LAST does not end at x 411");
    expect(lv_obj_get_style_text_align(last, LV_PART_MAIN) == LV_TEXT_ALIGN_RIGHT &&
               lv_obj_get_style_text_align(average, LV_PART_MAIN) == LV_TEXT_ALIGN_RIGHT,
           "a figure is not right-aligned");
  }
  // Some group was trained last week: its bar is drawn in its colour, not only the average mark.
  int32_t coloured = 0;
  for (uint32_t index = 0; index < 12; ++index) {
    const lv_area_t bar = get_area(get_child(get_child(rows, static_cast<int32_t>(index)), 1));
    const int32_t middle = bar.y1 + 8;
    coloured += is_drawn_in(bar.x1 + 4, middle, ui_kit::kColorBackground) ? 0 : 1;
  }
  expect(coloured >= 4, "the bars are not drawn");
  check_tab("stats.muscles");
}

void open_empty() {
  open_tab({.history = AppStart::History::none});
  expect_text("Log a session to see stats here");
  expect(!is_shown("Sessions"), "figures with nothing logged");
  expect(count_blocks() == 2, "not the switches and the line alone");
  tap("MUSCLES");
  expect_text("Log a session to see stats here");
  expect(!is_shown("Traps"), "rows with nothing logged");
  check_tab("stats.empty");
}

// How long one switch of the range takes here: the model, the view and its widgets (the board: Task 14).
void tap_timed(std::string_view text) {
  const auto start = std::chrono::steady_clock::now();
  tap(text);
  lv_refr_now(nullptr);
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
  std::printf("stats cost: tap %.*s rebuilt and drew in %lld us\n", static_cast<int>(text.size()), text.data(),
              static_cast<long long>(us.count()));
}

void open_all() {
  open_tab({.history = AppStart::History::year});
  open_layer_of_exercises();
  pick_exercise("Standing calf raises");  // in both routines: every session
  tap_timed("All");
  if (has_sim_failure()) return;
  expect_text("149");
  expect(!is_shown("Reps above each set"), "reps labels over monthly points");
  expect_text("New best");
  const std::vector<lv_area_t> points = ui_kit::get_point_chart_points(get_chart());
  expect(points.size() >= 11 && points.size() <= 13, std::to_string(points.size()) + " monthly points");
  expect(count_shown_words(get_chart()) <= 3 + 13, "more than the axes' words");
  check_points(11, false);  // the weights rise: every month is a new best
  check_tab("stats.all");
}

void open_remembers() {
  open_tab({});
  open_layer_of_exercises();
  pick_exercise("Standing calf raises");
  tap("MUSCLES");
  tap("1Y");
  tap("HOME");
  tap("STATS");
  expect_text("Traps");
  if (has_sim_failure()) return;
  const auto store_says = [](const char* key, std::string_view value) {
    const auto stored = get_sim_app_store()->read_string(key);
    expect(stored && *stored == value, std::string(key) + " is not " + std::string(value));
  };
  store_says("stats_view", "muscles");
  store_says("stats_range", "1y");
  start_sim_app({.keeps_stores = true});  // a restart
  tap("STATS");
  expect_text("Traps");
  tap("EXERCISE");
  expect_text("Standing calf raises");
  // The range's segment is still the one picked.
  lv_obj_t* ranges = get_child(get_child(get_column(), 0), 1);
  expect(lv_obj_has_state(get_child(ranges, 2), LV_STATE_CHECKED), "1Y is not the selected range");
}

}  // namespace

void add_sim_scenarios_stats(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "stats", open_stats);
  add_sim_scenario(scenarios, "stats.picker", open_picker);
  add_sim_scenario(scenarios, "stats.muscles", open_muscles);
  add_sim_scenario(scenarios, "stats.empty", open_empty);
  add_sim_scenario(scenarios, "stats.all", open_all);
  add_sim_scenario(scenarios, "stats.remembers", open_remembers);
}

}  // namespace sim
