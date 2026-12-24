// open_how_to_layer (SessionHowTo.dc.html): see session/ui/session_screen.h.
#include <string>

#include "copy/copy.h"
#include "exercises/ui/muscle_icon.h"
#include "session/ui/session_screen.h"
#include "ui_kit/widgets.h"

namespace session::ui {

void open_how_to_layer(lv_obj_t* screen, const exercises::Exercise& exercise) {
  using ui_kit::Gap;
  using ui_kit::Role;
  using ui_kit::Tone;
  const auto get_word = [](copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); };
  const ui_kit::Layer layer = ui_kit::open_layer(screen, get_word(copy::CopyId::how_to), {});
  ui_kit::set_edges(layer.body, Gap::columns, Gap::columns);

  lv_obj_t* row = ui_kit::line(layer.body, Gap::columns);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* box = ui_kit::make_outline_box(row, Tone::normal, false);
  exercises::make_exercise_picture(box, exercise, ui_kit::size(ui_kit::Size::picture));

  const bool has_note = !exercise.note.empty();
  lv_obj_t* note = ui_kit::paragraph(row, Role::item, has_note ? exercise.note : get_word(copy::CopyId::no_note),
                                     has_note ? Tone::normal : Tone::quiet);
  lv_obj_set_width(note, 0);
  lv_obj_set_flex_grow(note, 1);
}

}  // namespace session::ui
