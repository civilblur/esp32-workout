// The muscle icons and exercise pictures (compare MuscleIcons.dc.html and ExercisePictures.dc.html):
//   exercises.icons     the sheet's figures and routines at 38 px; each group alone, front and back, at 38 and 24 px
//   exercises.pictures  the 15 built-in pictures at 120 px, 3 x 5, in the sheet's order; exercises.picture_large one at
//                       232 px (a close look at the drawing) and an exercise without a picture at the HOW TO layer's
//                       120 px
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "exercises/model/seed_exercises.h"
#include "exercises/ui/muscle_icon.h"
#include "lvgl.h"
#include "sim_scenarios.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

using exercises::BodyView;
using exercises::MuscleGroup;

lv_obj_t* make_centred(lv_obj_t* parent, ui_kit::Gap gap) {
  lv_obj_t* row = ui_kit::wrap(parent, gap);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return row;
}

void open_icons_screen() {
  using enum MuscleGroup;
  struct Sample {
    std::vector<MuscleGroup> primary;
    std::vector<MuscleGroup> secondary;
  };
  const Sample singles[] = {
      {{chest}, {triceps, shoulders}}, {{back}, {biceps}},       {{shoulders}, {}},        {{biceps}, {forearms}},
      {{triceps}, {}},                 {{forearms}, {}},         {{core}, {}},             {{quads}, {glutes}},
      {{hamstrings}, {glutes}},        {{glutes}, {hamstrings}}, {{calves}, {}},           {{traps}, {}}};
  const Sample routines[] = {{{quads, chest, back}, {calves, triceps, biceps, shoulders}},
                             {{back, hamstrings, shoulders}, {glutes, calves, traps}},
                             {{chest, triceps}, {shoulders}},
                             {{back, biceps}, {forearms, traps}}};
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  // The sheet: one view each, and the routines front and back.
  lv_obj_t* row = nullptr;
  for (size_t i = 0; i < std::size(singles); ++i) {
    if (i % 6 == 0) row = make_centred(column, ui_kit::Gap::between_cards);
    exercises::make_muscle_icon(row, singles[i].primary, singles[i].secondary, BodyView::automatic, 38);
  }
  lv_obj_t* last = make_centred(column, ui_kit::Gap::between_cards);
  for (const Sample& routine : routines) {
    exercises::make_muscle_icon(last, routine.primary, routine.secondary, BodyView::both, 38);
  }
  // Every group alone, front and back.
  for (const int32_t figure_px : {38, 24}) {
    lv_obj_t* grid = make_centred(column, ui_kit::Gap::between_cards);
    for (int32_t group = 0; group < exercises::kMuscleGroupCount; ++group) {
      const std::array<MuscleGroup, 1> primary{static_cast<MuscleGroup>(group)};
      exercises::make_muscle_icon(grid, primary, {}, BodyView::both, figure_px);
    }
  }
  lv_screen_load(screen);
}

exercises::Exercise with_picture(std::string_view key) {
  exercises::Exercise exercise;
  exercise.picture = key;
  return exercise;
}

void open_pictures_screen() {
  constexpr std::string_view keys[] = {
      "front-squats",   "bench-press", "bent-over-rows", "calf-raises",    "biceps-curls",
      "lateral-raises", "sit-ups",     "shrugs",         "decline-fly",    "russian-twists",
      "deadlifts",      "shoulder-press", "decline-press", "reverse-raises", "skull-crushers"};
  lv_obj_t* screen = ui_kit::make_screen();
  // Three across, five rows: the screen is scrolled by hand, so the shot holds the first four (pictures_end the rest).
  lv_obj_t* grid = make_centred(ui_kit::make_scroll_column(screen), ui_kit::Gap::in_line);
  for (const std::string_view key : keys) exercises::make_exercise_picture(grid, with_picture(key), 120);
  lv_screen_load(screen);
}

// The same grid scrolled to its end: the last rows.
void open_pictures_end_screen() {
  open_pictures_screen();
  lv_obj_t* column = lv_obj_get_child(lv_screen_active(), 0);
  lv_obj_update_layout(column);
  lv_obj_scroll_to_y(column, lv_obj_get_scroll_bottom(column), LV_ANIM_OFF);
}

void open_large_picture_screen() {
  lv_obj_t* screen = ui_kit::make_screen();
  lv_obj_t* column = ui_kit::make_scroll_column(screen);
  lv_obj_t* row = make_centred(column, ui_kit::Gap::between_cards);
  exercises::make_exercise_picture(row, with_picture("shoulder-press"), 232);
  exercises::Exercise plain = exercises::make_seed_exercises().front();
  plain.picture.clear();
  exercises::make_exercise_picture(row, plain, ui_kit::size(ui_kit::Size::picture));
  lv_screen_load(screen);
}

}  // namespace

void add_sim_scenarios_exercises(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "exercises.icons", open_icons_screen);
  add_sim_scenario(scenarios, "exercises.pictures", open_pictures_screen);
  add_sim_scenario(scenarios, "exercises.pictures_end", open_pictures_end_screen);
  add_sim_scenario(scenarios, "exercises.picture_large", open_large_picture_screen);
}

}  // namespace sim
