// The trigger buttons page and a trigger button's page: see trigger/ui/trigger_pages.h.
#include "trigger/ui/trigger_pages.h"

#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"

namespace trigger::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

// The column of a row's two body lines (set_row_body_lines): its title's place.
lv_obj_t* get_body_lines(lv_obj_t* row) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) == 1) return child;
  }
  return nullptr;
}

// A switch row whose title is two body lines: the setting, then what it does now (warn: it can't work as set).
lv_obj_t* add_switch_lines(lv_obj_t* list, const std::string& title, const std::string& line, bool is_on,
                           bool is_line_warn, bool is_enabled, std::function<void(bool)> on_change) {
  lv_obj_t* row = ui_kit::add_switch_row(list, {title, {}}, is_on, std::move(on_change));
  ui_kit::set_row_body_lines(row, title, line);
  if (lv_obj_t* lines = get_body_lines(row)) {
    lv_obj_add_flag(lv_obj_get_child(lines, 1), ui_kit::kSlTextFlag);  // a label of the owner's: it may be cut
    if (is_line_warn) ui_kit::set_tone(lv_obj_get_child(lines, 1), Tone::warn);
    if (!is_enabled) ui_kit::set_tone(lv_obj_get_child(lines, 0), Tone::quiet);
  }
  ui_kit::set_switch_row_enabled(row, is_enabled);
  return row;
}

// "Label  Gym playlist ›": the name in body (DESIGN-LANGUAGE "Settings rows"), the value the owner's own text. A value
// the owner set (is_own) in the label colour; a hint, or what follows by itself, in the secondary one.
void add_value_row(lv_obj_t* list, const std::string& label, const std::string& value, std::function<void()> on_tap,
                   bool is_own = false) {
  lv_obj_t* row = ui_kit::add_list_row(list, {label, {}}, value, true, std::move(on_tap));
  if (!value.empty()) lv_obj_add_flag(lv_obj_get_child(row, 1), ui_kit::kSlTextFlag);
  if (is_own) ui_kit::set_tone(lv_obj_get_child(row, 1), Tone::label);
  lv_obj_t* name = ui_kit::text(ui_kit::replace_row_title(row), Role::body, label);
  lv_obj_set_width(name, LV_PCT(100));
  ui_kit::tags::tag(row, ui_kit::tags::get_tag(row)->kind).is_whole = true;
}

// A button as wide as its words.
lv_obj_t* add_word_button(lv_obj_t* parent, const std::string& words, ui_kit::ButtonStyle style,
                          std::function<void()> on_tap) {
  lv_obj_t* button = ui_kit::make_button(parent, {words, {}}, style, std::move(on_tap));
  const int32_t sides = 2 * (ui_kit::gap(Gap::columns) + lv_obj_get_style_border_width(button, LV_PART_MAIN));
  lv_obj_set_width(button, ui_kit::text_width(Role::button, words) + sides);
  return button;
}

// A refused write's line, warn, at the top of the column.
void add_not_saved(lv_obj_t* column, const std::string& not_saved) {
  if (not_saved.empty()) return;
  lv_obj_t* box = ui_kit::stack(column, Gap::paragraph);
  lv_obj_set_height(box, LV_SIZE_CONTENT);
  ui_kit::set_edges(box, Gap::paragraph, Gap::in_group);  // the column's next part keeps its own gap
  ui_kit::paragraph(box, Role::body, not_saved, Tone::warn);
}

void fill_list_column(lv_obj_t* column, const TriggerListView& view) {
  add_not_saved(column, view.not_saved);
  if (!view.log_in_line.empty()) {
    lv_obj_t* log_in = ui_kit::stack(column, Gap::in_group);
    lv_obj_set_height(log_in, LV_SIZE_CONTENT);
    ui_kit::paragraph(log_in, Role::body, view.log_in_line);
    add_word_button(log_in, view.log_in_action, ui_kit::ButtonStyle::filled, view.on_log_in);
  }
  if (!view.rows.empty()) {
    lv_obj_t* list = ui_kit::make_grouped_list(column);
    for (size_t index = 0; index < view.rows.size(); ++index) {
      const TriggerRow& row = view.rows[index];
      ui_kit::add_two_line_row(list, row.label, row.runs, row.is_workout_music ? view.workout_tag : std::string(),
                               view.is_rows_dim, [on_row = view.on_row, index] {
                                 if (on_row) on_row(index);
                               });
    }
  } else {
    lv_obj_t* empty = ui_kit::paragraph(column, Role::body, view.empty_text, Tone::quiet);
    if (lv_obj_get_index(empty) > 0) ui_kit::set_gap_before(empty, Gap::in_group);
  }
  if (view.can_add) {
    lv_obj_t* add = ui_kit::make_button(column, {view.add_text, {}},
                                        view.is_add_primary ? ui_kit::ButtonStyle::filled : ui_kit::ButtonStyle::plain,
                                        view.on_add, ui_kit::kIconAdd);
    ui_kit::set_gap_before(add, Gap::in_group);
  }
  lv_obj_t* settings = ui_kit::make_grouped_list(column);
  ui_kit::set_gap_before(settings, Gap::in_group);
  add_switch_lines(settings, view.auto_title, view.auto_line, view.is_auto_on, view.is_auto_line_warn,
                   view.can_switch_auto, view.on_auto);
}

void fill_edit_column(lv_obj_t* column, const TriggerEditView& view) {
  add_not_saved(column, view.not_saved);
  lv_obj_t* title = ui_kit::text_cut(column, Role::title, view.title);
  lv_obj_set_width(title, LV_PCT(100));
  lv_obj_t* list = ui_kit::make_grouped_list(column);
  ui_kit::set_gap_before(list, Gap::in_group);
  add_value_row(list, view.label_label, view.label_value, view.on_label, !view.is_label_hint);
  add_value_row(list, view.runs_label, view.runs_value, view.on_runs);
  add_switch_lines(list, view.workout_title, view.workout_line, view.is_workout_on, false, true, view.on_workout);
  if (view.delete_text.empty()) return;
  // At the page's foot, as far down as the rows leave room for.
  lv_obj_t* room = ui_kit::stack(column, Gap::paragraph);
  lv_obj_set_height(room, 0);
  lv_obj_set_flex_grow(room, 1);
  add_word_button(column, view.delete_text, ui_kit::ButtonStyle::quiet, view.on_delete);
}

}  // namespace

TriggerListPage open_trigger_list_page(const TriggerListView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  const TriggerListPage page{.screen = made.screen, .column = made.column};
  fill_list_column(page.column, view);
  lv_screen_load(page.screen);
  return page;
}

void fill_trigger_list_page(const TriggerListPage& page, const TriggerListView& view) {
  const int32_t scroll = lv_obj_get_scroll_y(page.column);
  lv_obj_clean(page.column);
  fill_list_column(page.column, view);
  lv_obj_update_layout(page.screen);
  lv_obj_scroll_to_y(page.column, scroll, LV_ANIM_OFF);
}

TriggerEditPage open_trigger_edit_page(const TriggerEditView& view) {
  const ui_kit::Page made = ui_kit::make_page({}, view.on_back, {view.back, {}});
  TriggerEditPage page{.screen = made.screen, .column = made.column};
  page.save_group = ui_kit::make_save_group(made.header, view.unsaved, view.save, view.on_save);
  ui_kit::update_save_group(page.save_group, view.is_dirty, view.can_save);
  fill_edit_column(page.column, view);
  lv_screen_load(page.screen);
  return page;
}

void fill_trigger_edit_page(const TriggerEditPage& page, const TriggerEditView& view) {
  lv_obj_clean(page.column);
  fill_edit_column(page.column, view);
  ui_kit::update_save_group(page.save_group, view.is_dirty, view.can_save);
}

}  // namespace trigger::ui
