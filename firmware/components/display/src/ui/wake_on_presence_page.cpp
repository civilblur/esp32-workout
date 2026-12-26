// The Wake on presence page: see display/ui/wake_on_presence_page.h.
#include "display/ui/wake_on_presence_page.h"

#include "ui_kit/widgets.h"

namespace display::ui {

using ui_kit::Gap;
using ui_kit::Role;
using ui_kit::Tone;

WakeOnPresencePage open_wake_on_presence_page(const WakeOnPresenceView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  WakeOnPresencePage page{.screen = made.screen};
  lv_obj_t* list = ui_kit::make_grouped_list(made.column);
  page.sensor_row = ui_kit::add_labelled_row(list, view.sensor_label, view.sensor_name, view.on_sensor);
  for (lv_obj_t*& note : page.notes) {
    note = ui_kit::paragraph(made.column, Role::body, {}, Tone::quiet);
    ui_kit::set_gap_before(note, Gap::under_header);
  }
  update_wake_on_presence_page(page, view);
  lv_screen_load(page.screen);
  return page;
}

void update_wake_on_presence_page(const WakeOnPresencePage& page, const WakeOnPresenceView& view) {
  ui_kit::set_labelled_row_value(page.sensor_row, view.sensor_name);
  ui_kit::set_labelled_row_state(page.sensor_row, view.state_text, view.is_state_dim ? Tone::quiet : Tone::normal);
  for (size_t index = 0; index < page.notes.size(); ++index) {
    lv_obj_t* note = page.notes[index];
    if (index >= view.notes.size()) {
      lv_obj_add_flag(note, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    ui_kit::set_text(note, view.notes[index].text);
    ui_kit::set_tone(note, view.notes[index].is_warn ? Tone::warn : Tone::quiet);
    lv_obj_remove_flag(note, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace display::ui
