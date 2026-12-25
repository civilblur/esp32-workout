#pragma once
// The how-to layer (GLOSSARY "How-to layer", SessionHowTo.dc.html): from the session screen's how-to button and the
// exercise editor's How to row.
#include "exercises/model/exercise.h"
#include "exercises/ui/exercise_edit_view.h"
#include "lvgl.h"

namespace exercises::ui {

// A look layer over screen: the exercise's picture with its note beside it (NOTE), then its steps (STEPS) at full
// width; without a note, the steps beside the picture. The body scrolls; × is its only exit.
void open_how_to_layer(lv_obj_t* screen, const Exercise& exercise, const HowToView& view);

}  // namespace exercises::ui
