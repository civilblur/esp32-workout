// fill_stats, open_stats_picker: see history/ui/stats_screen.h.
#include "history/ui/stats_screen.h"

#include <array>
#include <vector>

#include "ui_kit/roles.h"

namespace history::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
using ui_kit::Tone;

void add_switch(lv_obj_t* row, const std::vector<std::string>& words, int32_t selected,
                const std::function<void(int32_t)>& on_change) {
  std::vector<ui_kit::BilingualText> items;
  for (const std::string& word : words) items.push_back({word, {}});
  ui_kit::make_segmented(row, items, selected, on_change, {}, true, true);
}

// EXERCISE | MUSCLES at the left, the ranges at the right.
void add_switches(lv_obj_t* column, const StatsView& view) {
  lv_obj_t* row = ui_kit::line(column, Gap::in_line);
  lv_obj_set_size(row, LV_PCT(100), ui_kit::size(Size::switch_row));
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  add_switch(row, view.modes, view.mode, view.on_mode);
  add_switch(row, view.ranges, view.range, view.on_range);
}

void add_message(lv_obj_t* column, const std::string& words) {
  ui_kit::paragraph(column, Role::body, words, Tone::quiet);
}

// The exercise's name at the left, the figures at the right.
void add_head(lv_obj_t* column, const StatsView& view) {
  lv_obj_t* head = ui_kit::line(column, Gap::in_line);
  lv_obj_set_width(head, LV_PCT(100));
  if (!view.figures.empty()) {
    lv_obj_t* figures = ui_kit::line(head, Gap::columns);
    for (const StatsFigure& figure : view.figures) {
      lv_obj_t* pair = ui_kit::stack(figures, Gap::tight);
      lv_obj_set_width(pair, LV_SIZE_CONTENT);
      lv_obj_set_flex_align(pair, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
      ui_kit::text(pair, Role::label, figure.label);
      ui_kit::text(pair, Role::body, figure.value, figure.is_gain ? Tone::accent : Tone::normal);
    }
  }
  lv_obj_move_to_index(ui_kit::make_picker(head, view.exercise_name, view.on_picker), 0);
}

// Child 0 of the column: the switches; then the head, the chart and the legend.
void add_exercise_view(lv_obj_t* column, const StatsView& view) {
  add_head(column, view);
  if (!view.no_sets.empty()) return add_message(column, view.no_sets);
  if (!view.chart) return;
  lv_obj_t* chart = ui_kit::make_point_chart(column, *view.chart);
  lv_obj_set_height(chart, 0);
  lv_obj_set_flex_grow(chart, 1);

  std::vector<ui_kit::LegendItem> legend;
  if (!view.reps_legend.empty()) legend.push_back({ui_kit::LegendMark::open_point, view.reps_legend});
  legend.push_back({ui_kit::LegendMark::marked_point, view.best_legend});
  ui_kit::make_legend(column, legend);
}

// A row of the muscles table: the name's column, the middle, LAST and AVG.
lv_obj_t* add_table_row(lv_obj_t* parent, int32_t height) {
  lv_obj_t* row = ui_kit::line(parent, Gap::in_line);
  lv_obj_set_size(row, LV_PCT(100), height);
  return row;
}

lv_obj_t* add_value(lv_obj_t* row, Role role, const std::string& words, Tone tone = Tone::normal) {
  lv_obj_t* value = ui_kit::text(row, role, words, tone);
  lv_obj_set_width(value, ui_kit::size(Size::muscle_value));
  lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
  return value;
}

void add_muscle_view(lv_obj_t* column, const StatsView& view) {
  lv_obj_t* table = ui_kit::stack(column, Gap::tight);

  lv_obj_t* header = add_table_row(table, ui_kit::line_box(Role::label));
  lv_obj_t* title = ui_kit::text(header, Role::label, view.sets_header);
  lv_obj_set_width(title, ui_kit::size(Size::muscle_name));
  lv_obj_t* middle = ui_kit::line(header, Gap::paragraph);
  lv_obj_set_flex_grow(middle, 1);
  const std::array<ui_kit::LegendItem, 2> legend{{{ui_kit::LegendMark::main_part, view.main_legend},
                                                  {ui_kit::LegendMark::helping_part, view.helping_legend}}};
  ui_kit::make_legend(middle, legend);
  add_value(header, Role::label, view.last_header);
  add_value(header, Role::label, view.average_header);

  lv_obj_t* rows = ui_kit::stack(table, Gap::paragraph);
  for (const MuscleRow& muscle : view.muscles) {
    lv_obj_t* row = add_table_row(rows, ui_kit::size(Size::muscle_row));
    lv_obj_t* name = ui_kit::text(row, Role::body, muscle.name, muscle.is_idle ? Tone::quiet : Tone::normal);
    lv_obj_set_width(name, ui_kit::size(Size::muscle_name));
    lv_obj_t* bar = ui_kit::make_group_bar(row, muscle.bar);
    lv_obj_set_width(bar, 0);
    lv_obj_set_flex_grow(bar, 1);
    add_value(row, Role::body, muscle.last);
    add_value(row, Role::body, muscle.average, Tone::quiet);
  }
}

}  // namespace

void fill_stats(lv_obj_t* content, const StatsView& view) {
  ui_kit::set_edges(content, Gap::under_bar, Gap::under_bar);  // the switches' room takes the rest of the top's
  lv_obj_t* column = ui_kit::stack(content, Gap::in_group);
  lv_obj_set_height(column, 0);
  lv_obj_set_flex_grow(column, 1);
  add_switches(column, view);
  const uint32_t switches_end = lv_obj_get_child_count(column);
  if (!view.message.empty()) {
    add_message(column, view.message);
  } else if (!view.muscles.empty()) {
    add_muscle_view(column, view);
  } else if (!view.exercise_name.empty()) {
    add_exercise_view(column, view);
  }
  if (lv_obj_get_child_count(column) > switches_end) {
    ui_kit::set_gap_before(lv_obj_get_child(column, static_cast<int32_t>(switches_end)), Gap::under_bar);
  }
}

ui_kit::Layer open_stats_picker(lv_obj_t* screen, std::string_view title, std::span<const std::string> names,
                                int32_t selected, const std::function<void(int32_t index)>& on_pick) {
  const ui_kit::Layer layer = ui_kit::open_layer(screen, title, {});
  lv_obj_t* list = ui_kit::make_grouped_list(layer.body);
  for (size_t index = 0; index < names.size(); ++index) {
    const auto at = static_cast<int32_t>(index);
    lv_obj_t* row = ui_kit::add_check_row(list, {names[index], {}}, "", at == selected, [on_pick, at] { on_pick(at); });
    ui_kit::set_row_title_sl_text(row);
  }
  return layer;
}

}  // namespace history::ui
