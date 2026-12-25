#pragma once
// The exercise editor's widgets, built from its views (exercise_edit_view.h).
#include "exercises/ui/exercise_edit_view.h"
#include "lvgl.h"

namespace exercises::ui {

// The page on show. Its objects go with the screen.
struct ExerciseEditPage {
  lv_obj_t* screen = nullptr;  // its first child is the status bar
  lv_obj_t* column = nullptr;  // scrolls
  lv_obj_t* sets = nullptr;    // the steppers
  lv_obj_t* reps = nullptr;
  lv_obj_t* rest = nullptr;
};

// Builds the page and loads it.
ExerciseEditPage open_exercise_edit_page(const ExerciseEditView& view);
// The column built again, scrolled as it was. Never from an event of an object in it: it deletes them.
void fill_exercise_edit_page(ExerciseEditPage& page, const ExerciseEditView& view);
// The steppers' values and ends alone, in place: a held button keeps repeating.
void update_exercise_edit_steps(const ExerciseEditPage& page, const ExerciseEditView& view);

// A tap on a row closes the layer, then calls the view's callback.
void open_choice_layer(lv_obj_t* screen, const ChoiceView& view);

}  // namespace exercises::ui
