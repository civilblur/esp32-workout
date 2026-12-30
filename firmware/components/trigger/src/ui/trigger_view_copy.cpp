// The trigger buttons' views: see trigger/ui/trigger_views.h.
#include <algorithm>
#include <array>
#include <string>

#include "copy/copy.h"
#include "home_assistant/model/entity_domains.h"
#include "trigger/model/trigger_call.h"
#include "trigger/ui/trigger_views.h"

namespace trigger::ui {
namespace {

using copy::CopyId;
using ::home_assistant::HaStatus;

std::string get_text(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_text(CopyId id, std::string_view value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

bool is_continuation(char byte) { return (static_cast<unsigned char>(byte) & 0xC0U) == 0x80U; }

// The bytes of a UTF-8 text's first max_chars characters (all of it when shorter): never half a character.
size_t get_cut_size(std::string_view text, size_t max_chars) {
  size_t chars = 0;
  for (size_t index = 0; index < text.size(); ++index) {
    if (is_continuation(text[index])) continue;
    if (chars == max_chars) return index;
    ++chars;
  }
  return text.size();
}

std::string_view trim_end(std::string_view text) {
  while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
  return text;
}

bool is_same_id(const std::optional<journal::RecordId>& left, const journal::RecordId& right) {
  return left && *left == right;
}

}  // namespace

size_t get_label_char_count(std::string_view label) {
  return static_cast<size_t>(std::ranges::count_if(label, [](char byte) { return !is_continuation(byte); }));
}

std::string make_default_label(std::string_view name) {
  name = trim_end(name);
  const size_t cut = get_cut_size(name, kLabelMaxChars);
  if (cut == name.size()) return std::string(name);
  // The last word boundary within the cut: a space there, or the word ending right at it.
  if (name[cut] == ' ') return std::string(trim_end(name.substr(0, cut)));
  const size_t space = name.substr(0, cut).rfind(' ');
  if (space == std::string_view::npos || trim_end(name.substr(0, space)).empty()) {
    return std::string(name.substr(0, cut));  // the first word alone is longer: cut inside it
  }
  return std::string(trim_end(name.substr(0, space)));
}

std::string make_trigger_buttons_row_text(size_t count) {
  if (count == 0) return get_text(CopyId::none_yet);
  if (count == 1) return get_text(CopyId::trigger_count_one);
  return format_text(CopyId::trigger_count, std::to_string(count));
}

::home_assistant::PickerSpec make_trigger_picker_spec() {
  return {.title = get_text(CopyId::ha_runs),
          .domains = ::home_assistant::kActionDomains,
          .has_player_state_filter = false,
          .pinned_label = std::nullopt,
          .keep = {},
          .shows_states = true,
          .to_state_text = {},
          .is_state_shown = is_trigger_state_shown};
}

std::string find_entity_name(std::string_view entity_id, const std::vector<::home_assistant::EntityOption>& names) {
  const auto found = std::ranges::find_if(names, [entity_id](const ::home_assistant::EntityOption& option) {
    return std::string_view(option.entity_id) == entity_id;
  });
  return found == names.end() || found->name.empty() ? std::string(entity_id) : std::string(found->name);
}

TriggerListView make_trigger_list_view(const TriggerListInput& input) {
  TriggerListView view{.title = get_text(CopyId::trigger_buttons),
                       .back = get_text(CopyId::back),
                       .not_saved = input.not_saved,
                       .workout_tag = get_text(CopyId::workout_music),
                       .add_text = get_text(CopyId::trigger_add),
                       .auto_title = get_text(CopyId::auto_workout_music)};
  const bool is_logged_out = input.status == HaStatus::logged_out;
  if (is_logged_out) {
    view.log_in_line = get_text(CopyId::picker_log_in_first);
    view.log_in_action = get_text(CopyId::ha_log_in);
  }
  // The names only as Home Assistant gives them now: away or logged out, the ids.
  static const std::vector<::home_assistant::EntityOption> kNoNames;
  const std::vector<::home_assistant::EntityOption>& names =
      input.status == HaStatus::connected ? input.names : kNoNames;
  std::optional<std::string> workout_label;
  for (const TriggerButton& button : input.buttons) {
    const bool is_workout_music = is_same_id(input.workout_music_id, button.id);
    if (is_workout_music) workout_label = button.label;
    view.rows.push_back({.label = button.label,
                         .runs = format_text(CopyId::trigger_runs, find_entity_name(button.entity_id, names)),
                         .is_workout_music = is_workout_music});
  }
  view.is_rows_dim = is_logged_out;
  if (view.rows.empty()) view.empty_text = get_text(CopyId::trigger_none_yet);
  view.can_add = !is_logged_out;
  view.is_add_primary = view.rows.empty();
  view.is_auto_on = input.is_auto_on;
  view.can_switch_auto = workout_label.has_value() || input.is_auto_on;
  if (workout_label) {
    view.auto_line = format_text(CopyId::trigger_uses, *workout_label);
  } else {
    view.auto_line = get_text(CopyId::trigger_none_marked);
    view.is_auto_line_warn = input.is_auto_on;
  }
  return view;
}

TriggerDraft start_trigger_draft(const std::optional<TriggerButton>& saved, std::string entity_name) {
  TriggerDraft draft;
  if (saved) {
    draft.saved = *saved;
    draft.button = *saved;
  }
  draft.entity_name = std::move(entity_name);
  return draft;
}

bool is_new_trigger(const TriggerDraft& draft) { return draft.saved.id == journal::RecordId{}; }

bool is_trigger_dirty(const TriggerDraft& draft) {
  return draft.button.label != draft.saved.label || draft.button.entity_id != draft.saved.entity_id ||
         draft.button.is_workout_music != draft.saved.is_workout_music;
}

bool can_save_trigger(const TriggerDraft& draft) {
  return is_trigger_dirty(draft) && !draft.button.entity_id.empty() && !draft.button.label.empty();
}

void pick_trigger_entity(TriggerDraft& draft, const ::home_assistant::EntityOption& entity) {
  const std::string old_default = make_default_label(draft.entity_name);
  const bool follows = draft.button.label.empty() || (!old_default.empty() && draft.button.label == old_default);
  draft.button.entity_id = std::string(entity.entity_id);
  draft.entity_name = entity.name.empty() ? std::string(entity.entity_id) : std::string(entity.name);
  if (follows) draft.button.label = make_default_label(draft.entity_name);
}

void set_trigger_label(TriggerDraft& draft, std::string_view label) {
  label = label.substr(0, get_cut_size(label, kLabelMaxChars));
  draft.button.label = label.empty() ? make_default_label(draft.entity_name) : std::string(label);
}

TriggerEditView make_trigger_edit_view(const TriggerDraft& draft, const TriggerEditInput& input) {
  const TriggerButton& button = draft.button;
  TriggerEditView view{.back = get_text(CopyId::back),
                       .not_saved = input.not_saved,
                       .unsaved = get_text(CopyId::unsaved),
                       .save = get_text(CopyId::save),
                       .is_dirty = is_trigger_dirty(draft),
                       .can_save = can_save_trigger(draft),
                       .title = button.label.empty() ? get_text(CopyId::trigger_new) : button.label,
                       .label_label = get_text(CopyId::trigger_label),
                       .label_value = button.label.empty() ? get_text(CopyId::trigger_label_hint) : button.label,
                       .is_label_hint = button.label.empty() || (!draft.entity_name.empty() &&
                                                                 button.label == make_default_label(draft.entity_name)),
                       .runs_label = get_text(CopyId::ha_runs),
                       .runs_value = button.entity_id.empty() ? get_text(CopyId::not_set)
                                     : draft.entity_name.empty() ? button.entity_id
                                                                 : draft.entity_name,
                       .workout_title = get_text(CopyId::workout_music),
                       .is_workout_on = button.is_workout_music,
                       .delete_action = get_text(CopyId::delete_action),
                       .discard_question = get_text(CopyId::discard_question),
                       .discard_action = get_text(CopyId::discard)};
  const std::optional<TriggerButton>& other = input.other_workout_music;
  if (button.is_workout_music && other && !draft.saved.is_workout_music) {
    view.workout_line = format_text(CopyId::trigger_instead_of, other->label);
  } else if (!button.is_workout_music && other) {
    view.workout_line = format_text(CopyId::trigger_currently, other->label);
  } else {
    view.workout_line = get_text(CopyId::trigger_shown_in_session);
  }
  if (!is_new_trigger(draft)) {
    view.delete_text = get_text(CopyId::delete_trigger);
    const bool stops_music = draft.saved.is_workout_music && input.is_auto_on;
    view.delete_question = format_text(
        stops_music ? CopyId::delete_trigger_music_question : CopyId::delete_trigger_question, draft.saved.label);
  }
  return view;
}

std::optional<shared::Error> get_offline_tap_error(HaStatus status) {
  if (status == HaStatus::connected) return std::nullopt;
  return status == HaStatus::logged_out ? shared::Error::auth_rejected : shared::Error::network_unreachable;
}

media::ui::TapWords make_tap_words(const TriggerTapState& tap) {
  if (!tap.id) return {};
  switch (tap.phase) {
    case media::ui::TriggerTap::idle: return {};
    case media::ui::TriggerTap::sending: return {.text = get_text(CopyId::trigger_sending), .is_dim = true};
    case media::ui::TriggerTap::done: return {.text = get_text(CopyId::done)};
    case media::ui::TriggerTap::failed: break;
  }
  if (tap.error == shared::Error::auth_rejected) {
    return {.text = get_text(CopyId::picker_log_in_first), .is_dim = true};
  }
  const CopyId why = tap.error == shared::Error::timed_out ? CopyId::trigger_no_answer
                     : tap.error == shared::Error::remote_rejected || tap.error == shared::Error::unsupported
                         ? CopyId::trigger_refused
                         : CopyId::ha_cant_reach;
  return {.text = get_text(why), .is_warn = true};
}

namespace {

media::ui::TriggerButtonView make_button_view(const TriggerButton& button, bool is_workout_music,
                                              const TriggerTapState& tap, HaStatus status) {
  return {.label = button.label,
          .is_workout_music = is_workout_music,
          .tap = is_same_id(tap.id, button.id) ? tap.phase : media::ui::TriggerTap::idle,
          .is_dim = status != HaStatus::connected};
}

}  // namespace

media::ui::TriggersView make_triggers_view(const std::vector<TriggerButton>& buttons,
                                           const std::optional<journal::RecordId>& workout_music_id,
                                           const std::vector<TriggerTapState>& taps, HaStatus status) {
  media::ui::TriggersView view{.title = get_text(CopyId::triggers)};
  const auto find_tap = [&taps](const journal::RecordId& id) {
    const auto found = std::ranges::find_if(taps, [&id](const TriggerTapState& tap) { return is_same_id(tap.id, id); });
    return found == taps.end() ? TriggerTapState{} : *found;
  };
  for (const TriggerButton& button : buttons) {
    view.buttons.push_back(
        make_button_view(button, is_same_id(workout_music_id, button.id), find_tap(button.id), status));
  }
  // The latest tap of a button still shown.
  for (auto tap = taps.rbegin(); tap != taps.rend(); ++tap) {
    const bool is_shown = std::ranges::any_of(buttons, [&tap](const TriggerButton& button) {
      return is_same_id(tap->id, button.id);
    });
    if (is_shown) {
      view.said = make_tap_words(*tap);
      break;
    }
  }
  return view;
}

std::vector<TriggerButton> get_bar_buttons(const std::vector<TriggerButton>& buttons,
                                           const std::optional<journal::RecordId>& workout_music_id) {
  std::vector<TriggerButton> shown;
  for (const TriggerButton& button : buttons) {
    if (is_same_id(workout_music_id, button.id)) shown.push_back(button);
  }
  for (const TriggerButton& button : buttons) {
    if (shown.size() >= media::ui::kMaxBarTriggers) break;
    if (!is_same_id(workout_music_id, button.id)) shown.push_back(button);
  }
  if (shown.size() > media::ui::kMaxBarTriggers) shown.resize(media::ui::kMaxBarTriggers);
  return shown;
}

media::ui::BarTriggersView make_bar_triggers_view(const std::vector<TriggerButton>& bar_buttons,
                                                  const std::optional<journal::RecordId>& workout_music_id,
                                                  const std::vector<TriggerTapState>& taps, HaStatus status) {
  const media::ui::TriggersView row = make_triggers_view(bar_buttons, workout_music_id, taps, status);
  media::ui::BarTriggersView view{.buttons = row.buttons, .said = row.said};
  if (view.said.text.empty()) return view;
  // The label of the button the words are about: the latest tap of one shown.
  for (auto tap = taps.rbegin(); tap != taps.rend(); ++tap) {
    const auto found = std::ranges::find_if(bar_buttons, [&tap](const TriggerButton& button) {
      return is_same_id(tap->id, button.id);
    });
    if (found != bar_buttons.end()) {
      view.said_label = found->label;
      break;
    }
  }
  return view;
}

}  // namespace trigger::ui
