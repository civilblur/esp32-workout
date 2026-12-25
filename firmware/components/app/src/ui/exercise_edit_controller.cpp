// ExerciseEditController: see exercise_edit_controller.h.
#include "exercise_edit_controller.h"

#include <algorithm>
#include <utility>

#include "app/ui/exercise_edit_view_copy.h"
#include "copy/copy.h"
#include "exercises/ui/how_to_layer.h"
#include "ui_kit/widgets.h"

namespace app::ui {
namespace {

using exercises::Exercise;
using exercises::ui::Step;

std::string get_word(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

}  // namespace

ExerciseEditController::ExerciseEditController(const AppPorts& ports, Hooks hooks, routines::RoutineDraft& draft)
    : ports_(ports), hooks_(std::move(hooks)), draft_(draft) {}

ExerciseEditController::~ExerciseEditController() { *alive_ = false; }

bool ExerciseEditController::is_current(const std::weak_ptr<bool>& alive, uint32_t page) const {
  return !alive.expired() && page == page_number_ && !is_rebuilding_;
}

std::function<void()> ExerciseEditController::guard(std::function<void()> then) {
  return [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
    if (is_current(alive, page)) then();
  };
}

void ExerciseEditController::post(std::function<void()> then) {
  ports_.scheduler.post_job(
      [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
        if (!alive.expired() && page == page_number_) then();
      });
}

void ExerciseEditController::changed() {
  is_rebuilding_ = true;
  post([this] {
    is_rebuilding_ = false;
    exercises::ui::fill_exercise_edit_page(page_, make_view());
  });
}

const Exercise* ExerciseEditController::find_exercise() const {
  const routines::RoutineEntry* entry = routines::find_entry(draft_.routine, ref_);
  if (entry == nullptr) return nullptr;
  return routines::find_draft_exercise(draft_, ports_.training.get_state().exercises, entry->exercise_id);
}

void ExerciseEditController::edit(const std::function<void(Exercise&)>& change) {
  const Exercise* exercise = find_exercise();
  if (exercise == nullptr) return;
  routines::edit_exercise(draft_, ports_.training.get_state().exercises, exercise->id, change);
}

void ExerciseEditController::open(routines::EntryRef ref) {
  ref_ = ref;
  scroll_ = 0;
  show();
}

exercises::ui::ExerciseEditView ExerciseEditController::make_view() {
  // There is one: open is given an entry of the draft, and what takes it out of the draft leaves.
  exercises::ui::ExerciseEditView view =
      make_exercise_edit_view(draft_, ports_.training.get_state(), ref_).value_or(exercises::ui::ExerciseEditView{});
  view.on_back = guard([this] { post([this] { leave(); }); });
  view.on_step = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_](Step which, int32_t delta) {
    if (is_current(alive, page)) step(which, delta);
  };
  view.on_name = guard([this] { post([this] { open_name(); }); });
  view.on_note = guard([this] { post([this] { open_note(); }); });
  view.on_how = guard([this] {
    const Exercise* exercise = find_exercise();
    if (exercise != nullptr) exercises::ui::open_how_to_layer(page_.screen, *exercise, make_how_to_view(*exercise));
  });
  view.on_equipment = guard([this] {
    const Exercise* exercise = find_exercise();
    if (exercise == nullptr) return;
    open_choices(make_equipment_choices(*exercise), [this](const exercises::ui::Choice&, int32_t index) {
      edit([index](Exercise& changed) {
        exercises::set_equipment(changed, static_cast<exercises::Equipment>(index));
      });
    });
  });
  view.on_handle = guard([this] {
    const Exercise* exercise = find_exercise();
    if (exercise == nullptr) return;
    open_choices(make_handle_choices(*exercise, ports_.training.get_state()),
                 [this](const exercises::ui::Choice& choice, int32_t) {
                   edit([&choice](Exercise& changed) { changed.handle_id = choice.handle_id; });
                 });
  });
  view.on_primary = guard([this] {
    const Exercise* exercise = find_exercise();
    if (exercise == nullptr) return;
    open_choices(make_primary_choices(*exercise), [this](const exercises::ui::Choice& choice, int32_t) {
      edit([&choice](Exercise& changed) { changed.primary = choice.group.value_or(changed.primary); });
    });
  });
  view.on_secondary = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_](exercises::MuscleGroup group,
                                                                                       bool is_on) {
    if (!is_current(alive, page)) return;
    edit([group, is_on](Exercise& changed_exercise) {
      std::erase(changed_exercise.secondary, group);
      if (is_on) changed_exercise.secondary.push_back(group);
    });
    changed();  // the title's icon
  };
  view.on_remove = guard([this] {
    routines::remove_entry(draft_, ref_);
    post(hooks_.on_close);
    is_rebuilding_ = true;  // nothing more from this page
  });
  view.on_delete = guard([this] { ask_delete(); });
  return view;
}

void ExerciseEditController::show() {
  ++page_number_;
  is_rebuilding_ = false;
  page_ = exercises::ui::open_exercise_edit_page(make_view());
  lv_obj_update_layout(page_.screen);
  lv_obj_scroll_to_y(page_.column, scroll_, LV_ANIM_OFF);
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(page_.screen, 0));
}

void ExerciseEditController::step(Step which, int32_t delta) {
  const routines::RoutineEntry* entry = routines::find_entry(draft_.routine, ref_);
  if (entry == nullptr) return;
  if (which == Step::sets) routines::set_sets(draft_, ref_, entry->sets + delta);
  if (which == Step::reps) routines::set_reps(draft_, ref_, entry->reps + delta);
  if (which == Step::rest) routines::set_rest(draft_, ref_, entry->rest_s + delta * routines::kRestStepS);
  exercises::ui::update_exercise_edit_steps(page_, make_view());
}

void ExerciseEditController::open_text(ui_kit::TextEntrySpec spec, std::function<void(std::string)> on_done) {
  scroll_ = lv_obj_get_scroll_y(page_.column);
  ++page_number_;
  const auto is_on_show = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_] {
    return !alive.expired() && page == page_number_;
  };
  spec.return_word = get_word(copy::CopyId::done);
  spec.on_done = [this, is_on_show, on_done = std::move(on_done)](std::string typed) {
    if (!is_on_show()) return;
    post([this, on_done, typed = std::move(typed)] {
      on_done(typed);
      show();
    });
  };
  spec.on_back = [this, is_on_show] {
    if (is_on_show()) post([this] { show(); });
  };
  lv_obj_t* screen = ui_kit::open_text_entry_page(spec);
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(screen, 0));
}

void ExerciseEditController::open_name() {
  const Exercise* exercise = find_exercise();
  if (exercise == nullptr) return;
  ui_kit::TextEntrySpec spec;
  spec.label = get_word(copy::CopyId::exercise_name);
  spec.text = exercise->name;
  spec.max_bytes = kMaxExerciseNameBytes;
  open_text(std::move(spec), [this](const std::string& name) {
    edit([&name](Exercise& changed) { exercises::rename_exercise(changed, name); });
  });
}

void ExerciseEditController::open_note() {
  const Exercise* exercise = find_exercise();
  if (exercise == nullptr) return;
  ui_kit::TextEntrySpec spec;
  spec.label = get_word(copy::CopyId::note_row);
  spec.text = exercise->note;
  spec.max_bytes = kMaxExerciseNoteBytes;
  spec.allows_empty = true;
  spec.is_multi_line = true;
  open_text(std::move(spec), [this](const std::string& note) {
    edit([&note](Exercise& changed) { changed.note = note; });
  });
}

void ExerciseEditController::open_choices(
    exercises::ui::ChoiceView view,
    std::function<void(const exercises::ui::Choice& choice, int32_t index)> on_pick) {
  view.on_pick = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, choices = view.choices,
                  on_pick = std::move(on_pick)](int32_t index) {
    if (!is_current(alive, page) || index < 0 || static_cast<size_t>(index) >= choices.size()) return;
    on_pick(choices[static_cast<size_t>(index)], index);
    changed();
  };
  exercises::ui::open_choice_layer(page_.screen, view);
}

void ExerciseEditController::ask_delete() {
  const exercises::ui::ExerciseEditView asked = make_view();
  ui_kit::open_confirm(page_.screen, asked.delete_question, asked.delete_action, ui_kit::ButtonStyle::destructive,
                       guard([this] {
                         const Exercise* exercise = find_exercise();
                         if (exercise == nullptr) return;
                         routines::hide_exercise(draft_, ports_.training.get_state().exercises, exercise->id);
                         post(hooks_.on_close);
                         is_rebuilding_ = true;
                       }));
}

void ExerciseEditController::leave() {
  const std::function<void()> close = hooks_.on_close;  // a copy: the call frees the controller
  close();
}

}  // namespace app::ui
