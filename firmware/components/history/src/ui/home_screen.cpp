// fill_home, open_other_routines: see history/ui/home_screen.h.
#include "history/ui/home_screen.h"

#include <algorithm>
#include <array>

#include "ui_kit/text_case.h"

namespace history::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::TextPart;
using ui_kit::Tone;

// A column as wide as its widest line: a label over its figure.
lv_obj_t* make_readout_column(lv_obj_t* row, const std::string& label) {
  lv_obj_t* column = ui_kit::stack(row, Gap::tight);
  lv_obj_set_width(column, LV_SIZE_CONTENT);
  lv_obj_set_height(column, LV_SIZE_CONTENT);
  ui_kit::text(column, Role::label, label);
  return column;
}

// The figure in role and, small and dim on its baseline, its unit.
void add_figure(lv_obj_t* column, Role role, const std::string& value, const std::string& unit, Tone tone) {
  std::vector<TextPart> parts{{value, tone}};
  if (!unit.empty()) parts.push_back({" " + unit, Tone::quiet, Role::body});
  ui_kit::text_line(column, role, parts);
}

// THIS WEEK as the screen's one big figure; beside it LAST SESSION and, under that, the one notice. LAST SESSION starts
// on the first heat-map month (month_lefts, from the map's left edge, which is the row's) at least between_sections
// past the big figure: its label lines up with that month's.
void add_readouts(lv_obj_t* parent, const HomeView& view, const std::vector<int32_t>& month_lefts) {
  lv_obj_t* row = ui_kit::line(parent, Gap::between_sections);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* week = make_readout_column(row, view.week_label);
  add_figure(week, Role::numeral, view.week_value, view.week_unit, Tone::accent);
  lv_obj_update_layout(week);
  const int32_t gap = ui_kit::gap(Gap::between_sections);
  const int32_t first_left = lv_obj_get_width(week) + gap;
  const auto month = std::ranges::find_if(month_lefts, [first_left](int32_t left) { return left >= first_left; });
  if (month != month_lefts.end()) lv_obj_set_width(week, *month - gap);

  // in_group: LAST SESSION and a one-line notice stay within the big figure's height, so the heat map never moves.
  lv_obj_t* side = ui_kit::stack(row, Gap::in_group);
  lv_obj_set_width(side, 0);
  lv_obj_set_flex_grow(side, 1);
  lv_obj_set_height(side, LV_SIZE_CONTENT);
  lv_obj_t* last = make_readout_column(side, view.last_label);
  if (view.is_last_figure) {
    add_figure(last, Role::readout, view.last_value, ui_kit::to_upper_latin1(view.last_unit),
               view.is_last_overdue ? Tone::warn : Tone::normal);
  } else {
    // Words ("Today", "None yet") in the words' size: only figures read as big as THIS WEEK. They sit on a figure's
    // baseline in its line box, so the notice under them keeps its place.
    const std::vector<TextPart> parts{{view.last_value, view.has_last ? Tone::normal : Tone::quiet, Role::item}};
    ui_kit::text_line(last, Role::readout, parts);
  }
  if (!view.notice) return;
  lv_obj_t* notice = ui_kit::stack(side, Gap::tight);
  lv_obj_set_height(notice, LV_SIZE_CONTENT);
  ui_kit::text(notice, Role::label, view.notice->label, Tone::warn);
  ui_kit::paragraph(notice, Role::body, view.notice->text, Tone::warn);
}

// The label (NEXT, IN PROGRESS) and at the line's end the reason or the session's sets, both label-sized and dim, so
// the name's line below has the whole width.
void add_head(lv_obj_t* column, const HomeCard& card) {
  lv_obj_t* head = ui_kit::line(column, Gap::columns);
  lv_obj_set_width(head, LV_PCT(100));
  lv_obj_set_height(head, ui_kit::line_box(Role::label));
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_kit::text(head, Role::label, card.label);
  // Our words are never cut: the short reason when the whole one doesn't fit, else none.
  lv_obj_update_layout(column);
  const int32_t room = lv_obj_get_content_width(column) - ui_kit::text_width(Role::label, card.label) -
                       ui_kit::gap(Gap::columns);
  for (const std::string* detail : {&card.detail, &card.short_detail}) {
    if (!detail->empty() && ui_kit::text_width(Role::label, *detail) <= room) {
      ui_kit::text(head, Role::label, *detail);
      break;
    }
  }
}

// The routine's name and its variant's tag in the accent (both dim when the bar can't open); a name too long for the
// line is cut.
void add_name(lv_obj_t* column, const HomeCard& card) {
  lv_obj_t* row = ui_kit::line(column, Gap::in_line);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, ui_kit::line_box(Role::item));
  lv_obj_t* name = ui_kit::text_cut(row, Role::item, card.routine_name, card.is_enabled ? Tone::normal : Tone::quiet);
  int32_t tag_width = 0;
  if (!card.variant_tag.empty()) {
    lv_obj_t* tag = ui_kit::text(row, Role::item, card.variant_tag, card.is_enabled ? Tone::accent : Tone::quiet);
    lv_obj_update_layout(tag);
    tag_width = lv_obj_get_width(tag) + ui_kit::gap(Gap::in_line);
  }
  lv_obj_update_layout(column);
  const int32_t room = lv_obj_get_content_width(column) - tag_width;
  lv_obj_set_width(name, std::max<int32_t>(0, std::min(ui_kit::text_width(Role::item, card.routine_name), room)));
}

// The split bar: the head over the routine. The whole main part opens it; the chevron part, OTHER ROUTINE.
void add_bar(lv_obj_t* parent, const HomeView& view) {
  const HomeCard& card = *view.card;
  const ui_kit::SplitBar bar = ui_kit::make_split_bar(parent, card.can_open ? view.on_action : std::function<void()>{},
                                                      card.has_other ? view.on_other : std::function<void()>{});
  add_head(bar.column, card);
  if (!card.routine_name.empty()) add_name(bar.column, card);
  if (!card.is_enabled) ui_kit::set_split_bar_main_enabled(bar.root, false);
}

}  // namespace

void fill_home(lv_obj_t* content, const HomeView& view) {
  // The split bar spans the screen's width: the frame's side insets move onto the readouts' group. Its foot keeps the
  // frame's under_bar above the tab bar.
  lv_obj_set_style_pad_left(content, 0, 0);
  lv_obj_set_style_pad_right(content, 0, 0);
  lv_obj_t* home = ui_kit::stack(content, Gap::between_groups);
  ui_kit::set_inset_sides(home, ui_kit::Inset::screen);
  lv_obj_set_height(home, 0);
  lv_obj_set_flex_grow(home, 1);
  // As many weeks as reach the right margin.
  lv_obj_update_layout(home);
  ui_kit::HeatMapSpec heat_map = view.heat_map;
  heat_map.max_width = lv_obj_get_content_width(home);
  add_readouts(home, view, ui_kit::get_heat_map_month_lefts(heat_map));
  ui_kit::make_heat_map(home, heat_map);
  if (view.card) add_bar(content, view);
}

ui_kit::Layer open_other_routines(lv_obj_t* screen, std::string_view title, std::span<const RoutineRow> routines,
                                  const std::function<void(int32_t index)>& on_pick) {
  ui_kit::Layer layer = ui_kit::open_layer(screen, title, {});
  lv_obj_t* list = ui_kit::make_grouped_list(layer.body);
  for (size_t index = 0; index < routines.size(); ++index) {
    const RoutineRow& routine = routines[index];
    lv_obj_t* row = ui_kit::add_list_row(list, {routine.name, {}}, {}, false,
                                         [on_pick, index] { on_pick(static_cast<int32_t>(index)); });
    ui_kit::set_row_title_sl_text(row);
    if (!routine.tag.empty()) ui_kit::text(ui_kit::add_row_value(row), Role::label, routine.tag);
  }
  return layer;
}

}  // namespace history::ui
