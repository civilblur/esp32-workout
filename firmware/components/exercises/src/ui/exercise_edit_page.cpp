// open_exercise_edit_page, open_choice_layer: see exercises/ui/exercise_edit_page.h.
#include <algorithm>
#include <string>
#include <utility>

#include "exercises/ui/exercise_edit_page.h"
#include "exercises/ui/muscle_icon.h"
#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"

namespace exercises::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Size;
using ui_kit::Tone;

constexpr int32_t kSecondaryColumns = 4;

// To the layout check every row is its whole box, tappable or not.
void use_whole_row(lv_obj_t* row) { ui_kit::tags::tag(row, ui_kit::tags::get_tag(row)->kind).is_whole = true; }

// A block of the page: its parts from the left.
lv_obj_t* add_section(lv_obj_t* column) {
  lv_obj_t* section = ui_kit::stack(column, Gap::tight);
  lv_obj_set_height(section, LV_SIZE_CONTENT);
  if (lv_obj_get_index(section) > 0) ui_kit::set_gap_before(section, Gap::between_groups);
  return section;
}

// The user's own words may be cut; the copy table's words around them go with them.
void add_header(lv_obj_t* section, const std::string& words) { ui_kit::text_cut(section, Role::label, words); }

// A row's name in the row's own type, as the routine editor's Name and Type.
void set_row_label(lv_obj_t* row, const std::string& label) {
  lv_obj_t* name = ui_kit::text(ui_kit::replace_row_title(row), Role::body, label);
  lv_obj_set_width(name, LV_PCT(100));
  use_whole_row(row);
}

void add_title(lv_obj_t* column, const ExerciseEditView& view) {
  lv_obj_t* title = ui_kit::line(column, Gap::columns);
  lv_obj_set_width(title, LV_PCT(100));
  lv_obj_set_height(title, ui_kit::size(Size::touch));
  lv_obj_t* name = ui_kit::text_cut(title, Role::title, view.name);
  lv_obj_set_width(name, 0);
  lv_obj_set_flex_grow(name, 1);
  make_muscle_icon(title, std::span<const MuscleGroup>(&view.primary, 1), view.secondary, BodyView::both,
                   ui_kit::size(Size::figure_title));
}

lv_obj_t* add_step_row(lv_obj_t* list, const StepRow& step, Step which, const ExerciseEditView& view) {
  lv_obj_t* row = ui_kit::add_list_row(list, {step.label, {}}, {}, false, {});
  set_row_label(row, step.label);
  ui_kit::StepperSpec spec;
  spec.value = step.value;
  spec.can_less = step.can_less;
  spec.can_more = step.can_more;
  spec.is_wide = true;
  spec.value_role = Role::body;
  if (view.on_step) {
    spec.on_less = [on_step = view.on_step, which] { on_step(which, -1); };
    spec.on_more = [on_step = view.on_step, which] { on_step(which, 1); };
  }
  return ui_kit::make_stepper(row, spec);
}

void add_routine_section(ExerciseEditPage& page, const ExerciseEditView& view) {
  lv_obj_t* section = add_section(page.column);
  add_header(section, view.routine_section);
  lv_obj_t* list = ui_kit::make_grouped_list(section);
  page.sets = add_step_row(list, view.sets, Step::sets, view);
  page.reps = add_step_row(list, view.reps, Step::reps, view);
  page.rest = add_step_row(list, view.rest, Step::rest, view);
}

// "Name  Shoulder press ›". is_own: the value is the user's own text.
void add_link_row(lv_obj_t* list, const std::string& label, const std::string& value, bool is_own,
                  const std::function<void()>& on_tap) {
  lv_obj_t* row = ui_kit::add_list_row(list, {label, {}}, value, true, on_tap);
  if (is_own && !value.empty()) lv_obj_add_flag(lv_obj_get_child(row, 1), ui_kit::kSlTextFlag);
  set_row_label(row, label);
}

// "How to  5 steps [how-to icon]": it opens a look (the how-to layer), so it ends in the session screen's how-to icon,
// not a chevron.
void add_how_to_row(lv_obj_t* list, const ExerciseEditView& view) {
  lv_obj_t* row = ui_kit::add_list_row(list, {view.how_label, {}}, {}, false, view.on_how);
  lv_obj_t* value = ui_kit::add_row_value(row);
  ui_kit::text(value, Role::body, view.how, Tone::quiet);
  ui_kit::icon(value, ui_kit::kIconHowTo, Role::body, Tone::quiet);
  set_row_label(row, view.how_label);
}

// The note on one line: its width is measured as it is shown.
std::string to_one_line(std::string text) {
  std::ranges::replace(text, '\n', ' ');
  std::ranges::replace(text, '\r', ' ');
  return text;
}

void add_every_section(lv_obj_t* column, const ExerciseEditView& view) {
  lv_obj_t* section = add_section(column);
  ui_kit::text(section, Role::label, view.every_section);
  lv_obj_t* list = ui_kit::make_grouped_list(section);
  add_link_row(list, view.name_label, view.name, true, view.on_name);
  add_link_row(list, view.equipment_label, view.equipment, false, view.on_equipment);
  if (!view.handle_label.empty()) add_link_row(list, view.handle_label, view.handle, true, view.on_handle);
  add_link_row(list, view.primary_label, view.primary_name, false, view.on_primary);
  add_link_row(list, view.note_label, to_one_line(view.note), true, view.on_note);
  add_how_to_row(list, view);

  lv_obj_t* label = ui_kit::text(section, Role::label, view.secondary_section);
  ui_kit::set_gap_before(label, Gap::between_cards);
  lv_obj_t* grid = ui_kit::make_toggle_grid(section, kSecondaryColumns);
  for (const GroupToggle& toggle : view.toggles) {
    std::function<void(bool)> on_change;
    if (view.on_secondary) {
      on_change = [on_secondary = view.on_secondary, group = toggle.group](bool is_on) { on_secondary(group, is_on); };
    }
    ui_kit::add_toggle(grid, toggle.words, toggle.is_on, std::move(on_change));
  }
}

// A button as wide as its words, at most the page's width. is_own: the words hold the user's own, and may be cut.
void add_button(lv_obj_t* column, const std::string& words, ui_kit::ButtonStyle style, bool is_own,
                const std::function<void()>& on_tap) {
  lv_obj_t* section = add_section(column);
  lv_obj_t* button = ui_kit::make_button(section, {words, {}}, style, on_tap);
  const int32_t sides = 2 * (ui_kit::gap(Gap::columns) + lv_obj_get_style_border_width(button, LV_PART_MAIN));
  lv_obj_set_width(button, ui_kit::text_width(Role::button, words) + sides);
  lv_obj_set_style_max_width(button, LV_PCT(100), 0);
  if (is_own) lv_obj_add_flag(button, ui_kit::kSlTextFlag);
}

void fill_column(ExerciseEditPage& page, const ExerciseEditView& view) {
  add_title(page.column, view);
  add_routine_section(page, view);
  add_every_section(page.column, view);
  add_button(page.column, view.remove_label, ui_kit::ButtonStyle::plain, true, view.on_remove);
  add_button(page.column, view.delete_label, ui_kit::ButtonStyle::quiet, false, view.on_delete);
}

// Closes the layer, then calls `then`: the row holding this goes with the layer.
std::function<void()> close_then(const ui_kit::Layer& layer, std::function<void()> then) {
  return [layer, then = std::move(then)] {
    ui_kit::Layer held = layer;
    const std::function<void()> call = then;
    ui_kit::close_layer(held);
    if (call) call();
  };
}

}  // namespace

ExerciseEditPage open_exercise_edit_page(const ExerciseEditView& view) {
  const ui_kit::Page made = ui_kit::make_page({}, view.on_back, {view.back_label, {}});
  ui_kit::set_header_back_sl_text(made.header);
  ExerciseEditPage page{.screen = made.screen, .column = made.column};
  fill_column(page, view);
  lv_screen_load(page.screen);
  return page;
}

void fill_exercise_edit_page(ExerciseEditPage& page, const ExerciseEditView& view) {
  const int32_t scroll = lv_obj_get_scroll_y(page.column);
  lv_obj_clean(page.column);
  fill_column(page, view);
  lv_obj_update_layout(page.screen);
  lv_obj_scroll_to_y(page.column, scroll, LV_ANIM_OFF);
}

void update_exercise_edit_steps(const ExerciseEditPage& page, const ExerciseEditView& view) {
  ui_kit::update_stepper(page.sets, view.sets.value, view.sets.can_less, view.sets.can_more);
  ui_kit::update_stepper(page.reps, view.reps.value, view.reps.can_less, view.reps.can_more);
  ui_kit::update_stepper(page.rest, view.rest.value, view.rest.can_less, view.rest.can_more);
}

void open_choice_layer(lv_obj_t* screen, const ChoiceView& view) {
  const ui_kit::Layer layer = ui_kit::open_layer(screen, view.title, {});
  lv_obj_t* list = ui_kit::make_grouped_list(layer.body);
  for (size_t index = 0; index < view.choices.size(); ++index) {
    const Choice& choice = view.choices[index];
    std::function<void()> pick;
    if (view.on_pick) pick = [on_pick = view.on_pick, index] { on_pick(static_cast<int32_t>(index)); };
    lv_obj_t* row = ui_kit::add_check_row(list, {choice.words, {}}, {}, choice.is_selected,
                                          close_then(layer, std::move(pick)));
    if (choice.is_own) ui_kit::set_row_title_sl_text(row);
    if (choice.group) {
      const MuscleGroup group = *choice.group;
      lv_obj_move_to_index(make_muscle_icon(row, std::span<const MuscleGroup>(&group, 1), {}, BodyView::automatic,
                                            ui_kit::size(Size::figure_choice)),
                           0);
    }
  }
}

}  // namespace exercises::ui
