// open_add_exercise_layer, open_type_layer: see routines/ui/routine_edit_page.h.
#include <string>
#include <utility>

#include "exercises/ui/muscle_icon.h"
#include "routines/ui/routine_edit_page.h"
#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/widgets.h"

namespace routines::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

// Closes the layer, then calls `then`: the row holding this goes with the layer.
std::function<void()> close_then(const ui_kit::Layer& layer, std::function<void()> then) {
  return [layer, then = std::move(then)] {
    ui_kit::Layer held = layer;
    const std::function<void()> call = then;
    ui_kit::close_layer(held);
    if (call) call();
  };
}

void add_new_row(lv_obj_t* list, const ui_kit::Layer& layer, const AddExerciseView& view) {
  lv_obj_t* row = ui_kit::add_list_row(list, {view.new_label, {}}, {}, false, close_then(layer, view.on_new));
  lv_obj_t* words = ui_kit::text(ui_kit::replace_row_title(row), Role::button, view.new_label);
  lv_obj_set_width(words, LV_PCT(100));
  // The + in a box as wide as the figures below, so the names share one left edge.
  lv_obj_t* plus = ui_kit::make_glyph_button(row, ui_kit::kIconAdd, {});
  lv_obj_set_width(plus, ui_kit::size(ui_kit::Size::figure_choice));
  lv_obj_set_style_text_color(lv_obj_get_child(plus, 0), ui_kit::text_color(Role::button, Tone::normal), 0);
  lv_obj_move_to_index(plus, 0);
}

void add_choice_row(lv_obj_t* list, const ui_kit::Layer& layer, const AddExerciseView& view,
                    const ExerciseChoice& choice) {
  std::function<void()> pick;
  if (view.on_pick) pick = [on_pick = view.on_pick, id = choice.id] { on_pick(id); };
  lv_obj_t* row = ui_kit::add_list_row(list, {choice.name, {}}, {}, false, close_then(layer, std::move(pick)));
  lv_obj_t* name = ui_kit::text_cut(ui_kit::replace_row_title(row), Role::body, choice.name,
                                    choice.tag.empty() ? Tone::normal : Tone::quiet);
  lv_obj_set_width(name, LV_PCT(100));
  lv_obj_move_to_index(exercises::make_muscle_icon(row, choice.primary, choice.secondary,
                                                   exercises::BodyView::automatic,
                                                   ui_kit::size(ui_kit::Size::figure_choice)),
                       0);
  if (!choice.tag.empty()) ui_kit::text(row, Role::label, choice.tag);
}

}  // namespace

void open_add_exercise_layer(lv_obj_t* screen, const AddExerciseView& view) {
  const ui_kit::Layer layer = ui_kit::open_layer(screen, view.title, {});
  lv_obj_t* list = ui_kit::make_grouped_list(layer.body);
  add_new_row(list, layer, view);
  for (const ExerciseChoice& choice : view.rows) add_choice_row(list, layer, view, choice);
}

void open_type_layer(lv_obj_t* screen, const TypeView& view) {
  const ui_kit::Layer layer = ui_kit::open_layer(screen, view.title, {});
  lv_obj_t* list = ui_kit::make_grouped_list(layer.body);
  for (const TypeChoice& choice : view.choices) {
    std::function<void()> pick;
    if (view.on_pick) pick = [on_pick = view.on_pick, key = choice.key] { on_pick(key); };
    lv_obj_t* row = ui_kit::add_check_row(list, {choice.words, {}}, {}, choice.is_selected,
                                          close_then(layer, std::move(pick)));
    if (choice.is_custom) ui_kit::set_row_title_sl_text(row);
  }
}

}  // namespace routines::ui
