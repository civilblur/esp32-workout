// fill_home, open_other_routines: see history/ui/home_screen.h.
#include "history/ui/home_screen.h"

#include <algorithm>
#include <array>

#include "exercises/ui/muscle_icon.h"
#include "ui_kit/text_case.h"

namespace history::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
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

// The figure and, small and dim on its baseline, its unit.
void add_readout(lv_obj_t* column, const std::string& value, const std::string& unit, Tone tone) {
  std::vector<TextPart> parts{{value, tone}};
  if (!unit.empty()) parts.push_back({" " + unit, Tone::quiet, Role::body});
  ui_kit::text_line(column, Role::readout, parts);
}

void add_readouts(lv_obj_t* parent, const HomeView& view) {
  lv_obj_t* row = ui_kit::line(parent, Gap::between_sections);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  add_readout(make_readout_column(row, view.week_label), view.week_value, view.week_unit, Tone::accent);
  lv_obj_t* last = make_readout_column(row, view.last_label);
  if (view.has_last) {
    add_readout(last, view.last_value, ui_kit::to_upper_latin1(view.last_unit), Tone::normal);
  } else {
    ui_kit::text(last, Role::item, view.last_value, Tone::quiet);
  }

  if (!view.notice) return;
  lv_obj_t* notice = ui_kit::stack(row, Gap::tight);
  lv_obj_set_width(notice, 0);
  lv_obj_set_flex_grow(notice, 1);
  lv_obj_set_height(notice, LV_SIZE_CONTENT);
  ui_kit::text(notice, Role::label, view.notice->label, Tone::warn);
  ui_kit::paragraph(notice, Role::body, view.notice->text, Tone::warn);
}

// The routine's name in title and its variant's tag in the accent; a name too long for column is cut.
void add_title(lv_obj_t* column, const HomeCard& card) {
  lv_obj_t* row = ui_kit::line(column, Gap::in_line);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, ui_kit::line_box(Role::title));
  lv_obj_t* name = ui_kit::text_cut(row, Role::title, card.routine_name);
  int32_t tag_width = 0;
  if (!card.variant_tag.empty()) {
    lv_obj_t* tag = ui_kit::text(row, Role::title, card.variant_tag, Tone::accent);
    lv_obj_update_layout(tag);
    tag_width = lv_obj_get_width(tag) + ui_kit::gap(Gap::in_line);
  }
  lv_obj_update_layout(column);
  const int32_t room = lv_obj_get_content_width(column) - tag_width;
  lv_obj_set_width(name, std::min(ui_kit::text_width(Role::title, card.routine_name), room));
}

// A button as wide as its words, its sides Gap::columns wide.
lv_obj_t* add_button(lv_obj_t* row, const std::string& words, ui_kit::ButtonStyle style,
                     const std::function<void()>& on_tap) {
  lv_obj_t* button = ui_kit::make_button(row, {words, {}}, style, on_tap);
  const int32_t sides = 2 * (ui_kit::gap(Gap::columns) + lv_obj_get_style_border_width(button, LV_PART_MAIN));
  lv_obj_set_width(button, ui_kit::text_width(Role::button, words) + sides);
  return button;
}

void add_card(lv_obj_t* parent, const HomeView& view) {
  const HomeCard& card = *view.card;
  lv_obj_t* frame = ui_kit::make_cut_frame(parent);
  lv_obj_set_height(frame, 0);
  lv_obj_set_flex_grow(frame, 1);

  // The words and the muscle figure; it takes the room, so the buttons sit at the card's foot.
  lv_obj_t* top = ui_kit::line(frame, Gap::columns);
  lv_obj_set_width(top, LV_PCT(100));
  lv_obj_set_height(top, 0);
  lv_obj_set_flex_grow(top, 1);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* words = ui_kit::stack(top, Gap::tight);
  lv_obj_set_width(words, 0);
  lv_obj_set_flex_grow(words, 1);
  lv_obj_set_height(words, LV_SIZE_CONTENT);
  if (!card.primary.empty() || !card.secondary.empty()) {
    exercises::make_muscle_icon(top, card.primary, card.secondary, exercises::BodyView::both,
                                ui_kit::size(Size::figure_card));
  }
  ui_kit::text(words, Role::label, card.label);
  if (!card.routine_name.empty()) add_title(words, card);
  if (!card.detail.empty()) ui_kit::text(words, Role::body, card.detail, Tone::quiet);

  if (card.action.empty()) return;
  lv_obj_t* buttons = ui_kit::line(frame, Gap::in_line);
  lv_obj_set_width(buttons, LV_PCT(100));
  lv_obj_set_height(buttons, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  if (card.has_other) add_button(buttons, view.other_label, ui_kit::ButtonStyle::plain, view.on_other);
  lv_obj_t* action = add_button(buttons, card.action, ui_kit::ButtonStyle::filled, view.on_action);
  if (!card.is_action_enabled) ui_kit::set_button_enabled(action, false);
}

}  // namespace

void fill_home(lv_obj_t* content, const HomeView& view) {
  // Two groups under_header apart, not a margin on the card: LVGL leaves a margin out of a growing child's share.
  lv_obj_t* home = ui_kit::stack(content, Gap::under_header);
  lv_obj_set_height(home, 0);
  lv_obj_set_flex_grow(home, 1);
  lv_obj_t* history_group = ui_kit::stack(home, Gap::in_group);
  lv_obj_set_height(history_group, LV_SIZE_CONTENT);
  add_readouts(history_group, view);
  ui_kit::make_heat_map(history_group, view.heat_map);
  if (view.card) add_card(home, view);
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
