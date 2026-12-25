#pragma once
// The routine editor's widgets, built from its views (routine_edit_view.h).
#include "lvgl.h"
#include "routines/ui/routine_edit_view.h"

namespace routines::ui {

// The page on show. Its objects go with the screen.
struct RoutineEditPage {
  lv_obj_t* screen = nullptr;  // its first child is the status bar
  lv_obj_t* column = nullptr;  // scrolls
  lv_obj_t* save_group = nullptr;
  lv_obj_t* notice = nullptr;  // the refused save's line, under the header
};

// Builds the page and loads it.
RoutineEditPage open_routine_edit_page(const RoutineEditView& view);
// The column built again, scrolled as it was, and the header and the notice. Never from an event of a row's: it deletes
// them.
void fill_routine_edit_page(const RoutineEditPage& page, const RoutineEditView& view);
// The header and the notice alone, in place.
void update_routine_edit_header(const RoutineEditPage& page, const RoutineEditView& view);

// The layers: a tap on a row closes its layer, then calls the view's callback.
void open_add_exercise_layer(lv_obj_t* screen, const AddExerciseView& view);
void open_type_layer(lv_obj_t* screen, const TypeView& view);

}  // namespace routines::ui
