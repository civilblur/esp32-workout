// RoutineEditController: see routine_edit_controller.h.
#include "routine_edit_controller.h"

#include <utility>

#include "app/ui/routine_edit_view_copy.h"
#include "copy/copy.h"
#include "settings/ui/settings_view.h"
#include "suggestion/model/suggestion.h"
#include "ui_kit/widgets.h"

namespace app::ui {
namespace {

std::string get_word(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

}  // namespace

RoutineEditController::RoutineEditController(const AppPorts& ports, Hooks hooks)
    : ports_(ports), hooks_(std::move(hooks)) {}

RoutineEditController::~RoutineEditController() { *alive_ = false; }

std::function<void()> RoutineEditController::guard(std::function<void()> then) {
  return [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
    if (!alive.expired() && page == page_number_ && !is_saving_ && !is_rebuilding_) then();
  };
}

void RoutineEditController::post(std::function<void()> then) {
  ports_.scheduler.post_job(
      [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
        if (!alive.expired() && page == page_number_) then();
      });
}

void RoutineEditController::changed() {
  has_failed_ = false;
  rebuild();
}

void RoutineEditController::rebuild() {
  is_rebuilding_ = true;
  post([this] {
    is_rebuilding_ = false;
    routines::ui::fill_routine_edit_page(page_, make_view());
  });
}

void RoutineEditController::open(const journal::RecordId& routine_id) {
  const history::TrainingState& state = ports_.training.get_state();
  draft_ = routines::start_draft(state.routines, routine_id, get_word(copy::CopyId::new_routine),
                                 [this] { return ports_.training.make_record_id(); });
  show();
}

void RoutineEditController::open_new() {
  draft_ = routines::start_draft(ports_.training.get_state().routines, std::nullopt,
                                 get_word(copy::CopyId::new_routine),
                                 [this] { return ports_.training.make_record_id(); });
  open_routine_name(true);
}

routines::ui::RoutineEditView RoutineEditController::make_view() {
  const history::TrainingState& state = ports_.training.get_state();
  routines::ui::RoutineEditView view = make_routine_edit_view(
      draft_, state, is_reordering_, suggestion::get_next_variant(state, draft_.routine));
  view.has_failed = has_failed_;
  view.error = settings::ui::get_not_saved_text(ports_.training.get_status().state);
  view.on_back = guard([this] { leave(); });
  view.on_save = guard([this] { save(); });
  view.on_name = guard([this] { post([this] { open_routine_name(false); }); });
  view.on_type = guard([this] { open_type(); });
  view.on_reorder = guard([this] {
    is_reordering_ = !is_reordering_;
    changed();
  });
  view.on_add = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_](int32_t block) {
    if (!alive.expired() && page == page_number_ && !is_saving_ && !is_rebuilding_) open_add(block);
  };
  view.on_drop = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_](routines::EntryRef from,
                                                                                 routines::EntryRef onto) {
    if (alive.expired() || page != page_number_) return;
    if (is_saving_ || is_rebuilding_) {
      // Refused, but the row already moved on the screen: the rows go back to the draft's order (a pending rebuild
      // does that already).
      if (!is_rebuilding_) rebuild();
      return;
    }
    routines::drop_item(draft_, from, onto);
    changed();
  };
  view.on_exercise = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_](routines::EntryRef ref) {
    if (alive.expired() || page != page_number_ || is_saving_ || is_rebuilding_) return;
    post([this, ref] {
      scroll_ = lv_obj_get_scroll_y(page_.column);
      open_exercise(ref);
    });
  };
  view.on_add_variant = guard([this] {
    routines::add_variant(draft_);
    changed();
  });
  view.on_delete = guard([this] {
    const routines::ui::RoutineEditView asked = make_routine_edit_view(draft_, ports_.training.get_state(), false, -1);
    ui_kit::open_confirm(page_.screen, asked.delete_question, asked.delete_action, ui_kit::ButtonStyle::destructive,
                         guard([this] { delete_routine(); }));
  });
  return view;
}

void RoutineEditController::show() {
  ++page_number_;
  is_rebuilding_ = false;
  page_ = routines::ui::open_routine_edit_page(make_view());
  lv_obj_update_layout(page_.screen);
  lv_obj_scroll_to_y(page_.column, scroll_, LV_ANIM_OFF);
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(page_.screen, 0));
}

void RoutineEditController::open_name(const std::string& label, const std::string& text, size_t max_bytes,
                                      std::function<void(std::string)> on_done, std::function<void()> on_back) {
  ++page_number_;
  const auto is_on_show = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_] {
    return !alive.expired() && page == page_number_;
  };
  ui_kit::TextEntrySpec spec;
  spec.label = label;
  spec.text = text;
  spec.max_bytes = max_bytes;
  spec.return_word = get_word(copy::CopyId::done);
  spec.on_done = [this, is_on_show, on_done = std::move(on_done)](std::string typed) {
    if (!is_on_show()) return;
    post([on_done, typed = std::move(typed)] { on_done(typed); });
  };
  spec.on_back = [this, is_on_show, on_back = std::move(on_back)] {
    if (is_on_show()) post(on_back);
  };
  lv_obj_t* screen = ui_kit::open_text_entry_page(spec);
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(screen, 0));
}

void RoutineEditController::open_routine_name(bool is_first) {
  if (!is_first) scroll_ = lv_obj_get_scroll_y(page_.column);
  std::function<void()> on_back = [this] { show(); };
  if (is_first) on_back = hooks_.on_close;
  open_name(
      get_word(copy::CopyId::routine_name), is_first ? std::string{} : draft_.routine.name,
      routines::kMaxRoutineNameBytes,
      [this](std::string name) {
        routines::rename(draft_, name);
        has_failed_ = false;
        show();
      },
      std::move(on_back));
}

void RoutineEditController::open_exercise_name(int32_t block) {
  scroll_ = lv_obj_get_scroll_y(page_.column);
  open_name(
      get_word(copy::CopyId::exercise_name), {}, kMaxNewExerciseNameBytes,
      [this, block](std::string name) {
        routines::add_new_exercise(draft_, block, name, [this] { return ports_.training.make_record_id(); });
        has_failed_ = false;
        open_exercise(routines::get_last_entry(draft_.routine, block));
      },
      [this] { show(); });
}

void RoutineEditController::open_add(int32_t block) {
  routines::ui::AddExerciseView view = make_add_exercise_view(draft_, ports_.training.get_state());
  view.on_new = guard([this, block] { post([this, block] { open_exercise_name(block); }); });
  view.on_pick = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, block](journal::RecordId id) {
    if (!alive.expired() && page == page_number_) add_exercise(block, id);
  };
  routines::ui::open_add_exercise_layer(page_.screen, view);
}

void RoutineEditController::add_exercise(int32_t block, const journal::RecordId& id) {
  const exercises::Exercise* exercise =
      routines::find_draft_exercise(draft_, ports_.training.get_state().exercises, id);
  if (exercise == nullptr) return;
  routines::add_entry(draft_, block, *exercise);
  changed();
}

void RoutineEditController::open_type() {
  routines::ui::TypeView view = make_type_view(draft_, ports_.training.get_state());
  view.on_pick = [this, alive = std::weak_ptr<bool>(alive_), page = page_number_](const std::string& key) {
    if (alive.expired() || page != page_number_) return;
    routines::set_routine_type(draft_, key);
    changed();
  };
  routines::ui::open_type_layer(page_.screen, view);
}

void RoutineEditController::open_exercise(routines::EntryRef ref) {
  ++page_number_;  // the editor's page is left
  ExerciseEditController::Hooks hooks;
  hooks.on_page = hooks_.on_page;
  hooks.on_close = [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    RoutineEditController& self = *this;  // the reset frees this function and what it holds
    self.exercise_editor_.reset();
    self.has_failed_ = false;
    self.show();
  };
  exercise_editor_ = std::make_unique<ExerciseEditController>(ports_, std::move(hooks), draft_);
  exercise_editor_->open(ref);
}

void RoutineEditController::leave() {
  const std::function<void()> close = hooks_.on_close;
  if (!draft_.is_dirty) return post(close);
  const routines::ui::RoutineEditView view =
      make_routine_edit_view(draft_, ports_.training.get_state(), false, -1);
  ui_kit::open_confirm(page_.screen, view.discard_question, view.discard_label, ui_kit::ButtonStyle::destructive,
                       guard([this, close] { post(close); }));
}

void RoutineEditController::save() {
  if (routines::can_save(draft_)) write(draft_);
}

// The routine as stored: what was not saved goes with it.
void RoutineEditController::delete_routine() {
  routines::RoutineDraft deleted =
      routines::start_draft(ports_.training.get_state().routines, draft_.routine.id, draft_.routine.name,
                            [this] { return ports_.training.make_record_id(); });
  routines::delete_routine(deleted);
  write(deleted);
}

void RoutineEditController::write(const routines::RoutineDraft& draft) {
  const history::TrainingState& state = ports_.training.get_state();
  std::vector<journal::Record> records =
      routines::to_records(draft, state.exercises, state.rotation, ports_.record_time());
  if (records.empty()) return post(hooks_.on_close);
  is_saving_ = true;
  ports_.training.save(std::move(records),
                       [this, alive = std::weak_ptr<bool>(alive_)](shared::Result<void> result) {
                         if (alive.expired()) return;
                         is_saving_ = false;
                         if (result) return post(hooks_.on_close);
                         // A refusal may answer at once, inside SAVE's own tap: showing the line rebuilds nothing.
                         has_failed_ = true;
                         routines::ui::update_routine_edit_header(page_, make_view());
                       });
}

}  // namespace app::ui
