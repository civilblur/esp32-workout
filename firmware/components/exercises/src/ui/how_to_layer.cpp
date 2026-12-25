// open_how_to_layer: see exercises/ui/how_to_layer.h.
#include "exercises/ui/how_to_layer.h"

#include <string>

#include "exercises/ui/muscle_icon.h"
#include "ui_kit/widgets.h"

namespace exercises::ui {
namespace {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

// A label over its text, as written (line breaks kept). An empty text shows `empty` in quiet.
void add_block(lv_obj_t* parent, const std::string& label, const std::string& text, const std::string& empty) {
  lv_obj_t* block = ui_kit::stack(parent, Gap::tight);
  lv_obj_set_height(block, LV_SIZE_CONTENT);
  ui_kit::text(block, Role::label, label);
  ui_kit::paragraph(block, Role::body, text.empty() ? empty : text, text.empty() ? Tone::quiet : Tone::normal);
}

}  // namespace

void open_how_to_layer(lv_obj_t* screen, const Exercise& exercise, const HowToView& view) {
  const ui_kit::Layer layer = ui_kit::open_layer(screen, view.title, {});
  ui_kit::set_layer_title_sl_text(layer);  // the exercise's name may be cut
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
    add_block(beside, view.steps_label, exercise.how, view.no_steps);
    return;
  }
  add_block(beside, view.note_label, exercise.note, {});
  add_block(layer.body, view.steps_label, exercise.how, view.no_steps);
}

}  // namespace exercises::ui
