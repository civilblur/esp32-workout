// TriggerSettingsController: see trigger_settings_controller.h.
#include "trigger_settings_controller.h"

#include <string>
#include <utility>

#include "copy/copy.h"
#include "entity_picker_opening.h"
#include "settings/ui/settings_view.h"
#include "ui_kit/widgets.h"

namespace app::ui {

TriggerSettingsController::TriggerSettingsController(const AppPorts& ports, HaSettingsController& ha_settings,
                                                     Hooks hooks)
    : ports_(ports), ha_settings_(ha_settings), hooks_(std::move(hooks)), picker_source_(ports_.home_assistant) {}

TriggerSettingsController::~TriggerSettingsController() { *alive_ = false; }

void TriggerSettingsController::log(std::string_view line) const {
  if (ports_.log) ports_.log(line);
}

std::function<void()> TriggerSettingsController::post(std::function<void()> then) {
  return [this, alive = std::weak_ptr<bool>(alive_), then = std::move(then)] {
    if (alive.expired()) return;
    ports_.scheduler.post_job([alive, then] {
      if (!alive.expired()) then();
    });
  };
}

void TriggerSettingsController::open() {
  open_list();
  fetch_names();
}

void TriggerSettingsController::refresh() {
  if (ports_.home_assistant.get_status() == home_assistant::HaStatus::connected && names_.empty()) fetch_names();
  fill_list();
}

std::optional<trigger::TriggerButton> TriggerSettingsController::find_workout_music() const {
  return trigger::find_workout_music(ports_.training.get_state());
}

// The rows' names: RUNS' list (the action entities), read once; again when Home Assistant connects.
void TriggerSettingsController::fetch_names() {
  if (is_fetching_names_ || ports_.home_assistant.get_status() != home_assistant::HaStatus::connected) return;
  is_fetching_names_ = true;
  picker_source_.fetch(trigger::ui::make_trigger_picker_spec(),
                       [this, alive = std::weak_ptr<bool>(alive_)](
                           shared::Result<std::vector<home_assistant::EntityOption>> result) {
                         if (alive.expired()) return;
                         auto held = std::make_shared<shared::Result<std::vector<home_assistant::EntityOption>>>(
                             std::move(result));
                         ports_.scheduler.post_job([this, alive, held] {
                           if (alive.expired()) return;
                           is_fetching_names_ = false;
                           if (*held) names_ = std::move(**held);
                           fill_list();
                         });
                       });
}

trigger::ui::TriggerListView TriggerSettingsController::make_list_view() {
  buttons_ = ha_settings_.get_triggers();
  const std::optional<trigger::TriggerButton> workout_music = find_workout_music();
  trigger::ui::TriggerListView view = trigger::ui::make_trigger_list_view(
      {.buttons = buttons_,
       .workout_music_id = workout_music ? std::optional(workout_music->id) : std::nullopt,
       .names = names_,
       .status = ports_.home_assistant.get_status(),
       .is_auto_on = ha_settings_.get_settings().auto_workout_music,
       .not_saved = make_not_saved()});
  view.on_back = post([this] {
    if (hooks_.on_close) hooks_.on_close();
  });
  view.on_log_in = post([this] {
    if (hooks_.open_home_assistant) hooks_.open_home_assistant();
  });
  view.on_row = [this, alive = std::weak_ptr<bool>(alive_)](size_t row) {
    if (alive.expired() || row >= buttons_.size()) return;
    post([this, button = buttons_[row]] { open_edit(button); })();
  };
  view.on_add = post([this] { open_edit(std::nullopt); });
  view.on_auto = [this, alive = std::weak_ptr<bool>(alive_)](bool is_on) {
    if (alive.expired()) return;
    log(is_on ? "trigger: auto workout music on" : "trigger: auto workout music off");
    has_failed_ = false;
    // A refusal puts the record's value back (HaSettingsController) and says so here.
    ha_settings_.change_settings([is_on](home_assistant::HaSettings& settings) { settings.auto_workout_music = is_on; },
                                 [this, alive](shared::Result<void> result) {
                                   if (alive.expired()) return;
                                   if (!result) log("trigger: auto workout music not saved");
                                   post([this, is_saved = result.has_value()] {
                                     has_failed_ = !is_saved;
                                     fill_list();
                                   })();
                                 });
    post([this] { fill_list(); })();
  };
  return view;
}

// The line of a refused write: why, from the journal's state (the routine editor's words).
std::string TriggerSettingsController::make_not_saved() const {
  return has_failed_ ? settings::ui::get_not_saved_text(ports_.training.get_status().state) : std::string();
}

void TriggerSettingsController::open_list() {
  edit_ = {};
  has_failed_ = false;
  list_ = trigger::ui::open_trigger_list_page(make_list_view());
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(list_.screen, 0));
}

void TriggerSettingsController::fill_list() {
  if (list_.screen != nullptr) trigger::ui::fill_trigger_list_page(list_, make_list_view());
}

void TriggerSettingsController::open_edit(std::optional<trigger::TriggerButton> saved) {
  if (saved) {
    // Of two buttons marked workout music (one per side) only the one changed last is it: this page says so.
    const std::optional<trigger::TriggerButton> workout_music = find_workout_music();
    saved->is_workout_music = workout_music && workout_music->id == saved->id;
  }
  const std::string name =
      saved ? trigger::ui::find_entity_name(saved->entity_id, names_) : std::string();
  draft_ = trigger::ui::start_trigger_draft(saved, saved && name != saved->entity_id ? name : std::string());
  is_saving_ = false;
  has_failed_ = false;
  show_edit();
}

trigger::ui::TriggerEditView TriggerSettingsController::make_edit_view() {
  std::optional<trigger::TriggerButton> other = find_workout_music();
  if (other && other->id == draft_.saved.id) other.reset();
  trigger::ui::TriggerEditView view = trigger::ui::make_trigger_edit_view(
      draft_, {.other_workout_music = other,
               .is_auto_on = ha_settings_.get_settings().auto_workout_music,
               .not_saved = make_not_saved()});
  view.on_back = post([this] { leave_edit(); });
  view.on_save = post([this] { save(); });
  view.on_label = post([this] { open_label(); });
  view.on_runs = post([this] { open_runs(); });
  view.on_workout = [this, alive = std::weak_ptr<bool>(alive_)](bool is_on) {
    if (alive.expired()) return;
    draft_.button.is_workout_music = is_on;
    post([this] { fill_edit(); })();
  };
  if (!view.delete_text.empty()) {
    view.on_delete = post([this] {
      if (edit_.screen == nullptr) return;
      const trigger::ui::TriggerEditView asked = make_edit_view();
      ui_kit::open_confirm(edit_.screen, asked.delete_question, asked.delete_action,
                           ui_kit::ButtonStyle::destructive, post([this] { delete_button(); }));
    });
  }
  return view;
}

void TriggerSettingsController::show_edit() {
  list_ = {};
  edit_ = trigger::ui::open_trigger_edit_page(make_edit_view());
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(edit_.screen, 0));
}

void TriggerSettingsController::fill_edit() {
  if (edit_.screen != nullptr) trigger::ui::fill_trigger_edit_page(edit_, make_edit_view());
}

void TriggerSettingsController::open_label() {
  ui_kit::TextEntrySpec spec;
  spec.label = std::string(copy::get_copy(copy::CopyId::trigger_label, copy::Language::en));
  spec.text = draft_.button.label;
  spec.max_chars = trigger::ui::kLabelMaxChars;  // the keyboard stops there, with a count (TriggerEdit.dc.html)
  spec.allows_empty = true;  // emptied: the entity's name again
  spec.return_word = std::string(copy::get_copy(copy::CopyId::done, copy::Language::en));
  spec.on_done = [this, alive = std::weak_ptr<bool>(alive_)](std::string typed) {
    if (alive.expired()) return;
    post([this, typed = std::move(typed)] {
      trigger::ui::set_trigger_label(draft_, typed);
      show_edit();
    })();
  };
  spec.on_back = post([this] { show_edit(); });
  edit_ = {};
  lv_obj_t* screen = ui_kit::open_text_entry_page(spec);
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(screen, 0));
}

void TriggerSettingsController::open_runs() {
  if (edit_.screen == nullptr) return;
  std::optional<std::string> selected;
  if (!draft_.button.entity_id.empty()) selected = draft_.button.entity_id;
  open_owned_picker(edit_.screen,
                    {.source = picker_source_,
                     .scheduler = ports_.scheduler,
                     .alive = alive_,
                     .open_ha_page =
                         [this] {
                           if (hooks_.open_home_assistant) hooks_.open_home_assistant();
                         }},
                    trigger::ui::make_trigger_picker_spec(), std::move(selected),
                    [this](std::optional<home_assistant::EntityOption> option) {
                      if (!option) return;
                      trigger::ui::pick_trigger_entity(draft_, *option);
                      fill_edit();
                    });
}

// BACK: with changes, Discard changes? first (the routine editor's box).
void TriggerSettingsController::leave_edit() {
  if (edit_.screen == nullptr) return;
  if (!trigger::ui::is_trigger_dirty(draft_)) return open_list();
  const trigger::ui::TriggerEditView view = make_edit_view();
  ui_kit::open_confirm(edit_.screen, view.discard_question, view.discard_action, ui_kit::ButtonStyle::destructive,
                       post([this] { open_list(); }));
}

void TriggerSettingsController::save() {
  if (is_saving_ || !trigger::ui::can_save_trigger(draft_)) return;
  is_saving_ = true;
  has_failed_ = false;
  log(trigger::ui::is_new_trigger(draft_) ? "trigger: button added" : "trigger: button saved");
  ha_settings_.save_trigger(draft_.button, [this, alive = std::weak_ptr<bool>(alive_)](shared::Result<void> result) {
    if (alive.expired()) return;
    post([this, is_saved = result.has_value()] {
      is_saving_ = false;
      if (!is_saved) {
        // The page stays with its edits and says why; SAVE can be tried again.
        log("trigger: button not saved");
        has_failed_ = true;
        return fill_edit();
      }
      if (edit_.screen != nullptr) open_list();
    })();
  });
}

// The list once the delete is stored; refused, the button's page stays and says so.
void TriggerSettingsController::delete_button() {
  if (is_saving_) return;
  is_saving_ = true;
  has_failed_ = false;
  ha_settings_.delete_trigger(draft_.saved.id, [this, alive = std::weak_ptr<bool>(alive_)](shared::Result<void> result) {
    if (alive.expired()) return;
    post([this, is_deleted = result.has_value()] {
      is_saving_ = false;
      if (!is_deleted) {
        log("trigger: button not deleted");
        has_failed_ = true;
        return fill_edit();
      }
      log("trigger: button deleted");
      if (edit_.screen != nullptr) open_list();
    })();
  });
}

}  // namespace app::ui
