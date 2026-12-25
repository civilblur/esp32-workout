// open_how_to_layer: see exercises/ui/how_to_layer.h.
#include "exercises/ui/how_to_layer.h"

#include <algorithm>
#include <string>
#include <vector>

#include "exercises/ui/muscle_icon.h"
#include "ui_kit/widgets.h"

namespace exercises::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

// A label over its block.
lv_obj_t* add_block(lv_obj_t* parent, const std::string& label) {
  lv_obj_t* block = ui_kit::stack(parent, Gap::tight);
  lv_obj_set_height(block, LV_SIZE_CONTENT);
  ui_kit::text(block, Role::label, label);
  return block;
}

void add_note(lv_obj_t* parent, const HowToView& view, const std::string& note) {
  ui_kit::paragraph(add_block(parent, view.note_label), Role::body, note);
}

// One step a line, Gap::in_group apart; a step's number, as written, hangs left of its wrapped lines.
void add_steps(lv_obj_t* parent, const HowToView& view, const std::string& how) {
  lv_obj_t* block = add_block(parent, view.steps_label);
  const std::vector<HowToStep> steps = split_steps(how);
  if (steps.empty()) {
    ui_kit::paragraph(block, Role::body, view.no_steps, Tone::quiet);
    return;
  }
  lv_obj_t* list = ui_kit::stack(block, Gap::in_group);
  lv_obj_set_height(list, LV_SIZE_CONTENT);
  int32_t number_width = 0;
  for (const HowToStep& step : steps) number_width = std::max(number_width, ui_kit::text_width(Role::body, step.number));
  for (const HowToStep& step : steps) {
    if (step.number.empty()) {
      ui_kit::paragraph(list, Role::body, step.text);
      continue;
    }
    lv_obj_t* row = ui_kit::line(list, Gap::in_line);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t* number = ui_kit::text(row, Role::body, step.number);
    lv_obj_set_width(number, number_width);
    lv_obj_t* words = ui_kit::paragraph(row, Role::body, step.text);
    lv_obj_set_width(words, 0);
    lv_obj_set_flex_grow(words, 1);
  }
}

}  // namespace

void open_how_to_layer(lv_obj_t* screen, const Exercise& exercise, const HowToView& view) {
  ui_kit::Layer layer = ui_kit::open_layer(screen, view.title, {});
  ui_kit::set_layer_title_two_lines(layer, view.title);  // the exercise's name, its end kept
  ui_kit::set_edges(layer.body, Gap::columns, Gap::columns);

  lv_obj_t* top = ui_kit::line(layer.body, Gap::columns);
  lv_obj_set_width(top, LV_PCT(100));
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* box = ui_kit::make_outline_box(top, Tone::normal, false);
  make_exercise_picture(box, exercise, ui_kit::size(ui_kit::Size::picture));

  lv_obj_t* beside = ui_kit::stack(top, Gap::between_cards);
  lv_obj_set_width(beside, 0);
  lv_obj_set_flex_grow(beside, 1);
  lv_obj_set_height(beside, LV_SIZE_CONTENT);
  if (exercise.note.empty()) {
    add_steps(beside, view, exercise.how);  // no NOTE block: the steps beside the picture
    return;
  }
  add_note(beside, view, exercise.note);
  add_steps(layer.body, view, exercise.how);
}

}  // namespace exercises::ui
