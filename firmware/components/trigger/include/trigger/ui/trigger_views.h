#pragma once
// What the trigger buttons' screens show, as plain data with every word from the copy table (no LVGL;
// src/ui/trigger_view_copy.cpp): Settings → HOME ASSISTANT's Trigger buttons row, the trigger buttons page
// (TriggerButtons.dc.html), a trigger button's page (TriggerEdit.dc.html) and its draft, RUNS' picker, and a trigger
// tap on MUSIC's TRIGGERS row and the media bar's WORKOUT MUSIC button (Music.dc.html, SessionSet.dc.html; GLOSSARY
// "Trigger tap"). The app's controllers add the callbacks.
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/port/ha_connection.h"
#include "home_assistant/service/entity_picker_source.h"
#include "journal/model/record.h"
#include "media/ui/media_view.h"
#include "shared/model/error.h"
#include "trigger/model/trigger_record.h"

namespace trigger::ui {

// A label's most (GLOSSARY "Trigger record": 16 characters, counted as UTF-8 code points, so a web-made å or 跑 is one).
inline constexpr size_t kLabelMaxChars = 16;

// The characters (UTF-8 code points) of a label.
size_t get_label_char_count(std::string_view label);

// The label a picked entity gives: its name, cut at the last word boundary within kLabelMaxChars (inside the word,
// on a character's edge, when the first word alone is longer), trailing spaces dropped.
std::string make_default_label(std::string_view name);

// Settings → HOME ASSISTANT's Trigger buttons value: None yet, 1 button, {0} buttons.
std::string make_trigger_buttons_row_text(size_t count);

// RUNS' picker: scripts, scenes, automations and buttons (kActionDomains) with their segments, no None (a button must
// run something); only automations show their state, On / Off (is_trigger_state_shown).
::home_assistant::PickerSpec make_trigger_picker_spec();

// ---- The trigger buttons page ----

struct TriggerListInput {
  std::vector<TriggerButton> buttons;                // shown, in their order (make_trigger_list)
  std::optional<journal::RecordId> workout_music_id;  // find_workout_music's
  // The entities' names as Home Assistant reported them (RUNS' picker's list); empty: not read.
  std::vector<::home_assistant::EntityOption> names;
  ::home_assistant::HaStatus status = ::home_assistant::HaStatus::logged_out;
  bool is_auto_on = false;  // ha_settings.auto_workout_music
  std::string not_saved;    // a refused write's line (settings::ui::get_not_saved_text); empty: none
};

struct TriggerRow {
  std::string label;
  std::string runs;  // Runs {name}; the entity id while names can't be read (unreachable, logged out, not read yet)
  bool is_workout_music = false;  // the WORKOUT MUSIC tag
};

struct TriggerListView {
  std::string title;  // Trigger buttons
  std::string back;
  std::string not_saved;  // warn, at the top: the auto switch's change was refused; empty: none
  std::string log_in_line;    // logged out: Log in to Home Assistant first; empty: none
  std::string log_in_action;  // LOG IN, under it
  std::vector<TriggerRow> rows;
  bool is_rows_dim = false;  // logged out: the rows dim (still open their page)
  std::string workout_tag;   // WORKOUT MUSIC
  std::string empty_text;    // no buttons: No trigger buttons yet
  std::string add_text;      // ADD TRIGGER BUTTON
  bool can_add = true;       // hidden while logged out (its picker needs Home Assistant)
  bool is_add_primary = false;  // the main action while there are no buttons
  std::string auto_title;    // Play workout music when a session starts
  std::string auto_line;     // Uses {label}, or No button is marked workout music
  bool is_auto_line_warn = false;  // on with no marked button
  bool is_auto_on = false;
  bool can_switch_auto = false;  // off with no marked button: can't be turned on
  std::function<void()> on_back = {};
  std::function<void()> on_log_in = {};
  std::function<void(size_t row)> on_row = {};
  std::function<void()> on_add = {};
  std::function<void(bool is_on)> on_auto = {};
};

TriggerListView make_trigger_list_view(const TriggerListInput& input);

// The id an entity is known by on the page: its name when Home Assistant gave one, else its id.
std::string find_entity_name(std::string_view entity_id, const std::vector<::home_assistant::EntityOption>& names);

// ---- A trigger button's page: a draft (DESIGN-LANGUAGE "Saving edits") ----

struct TriggerDraft {
  TriggerButton button;    // as edited; id journal::RecordId{}: a new button
  TriggerButton saved;     // as stored (a new one: empty), is_workout_music as it counts (find_workout_music)
  std::string entity_name;  // the entity's name, for the label rule; empty: not known
};

// A draft of a stored button (its is_workout_music: whether it is the workout music now), or of a new one.
TriggerDraft start_trigger_draft(const std::optional<TriggerButton>& saved, std::string entity_name);
bool is_new_trigger(const TriggerDraft& draft);
bool is_trigger_dirty(const TriggerDraft& draft);
bool can_save_trigger(const TriggerDraft& draft);  // something changed and Runs is set
// RUNS picked: the entity, and the label follows it when it is empty or still the old entity's default label.
void pick_trigger_entity(TriggerDraft& draft, const ::home_assistant::EntityOption& entity);
// LABEL typed (cut to kLabelMaxChars); an emptied field takes the entity's default label again.
void set_trigger_label(TriggerDraft& draft, std::string_view label);

struct TriggerEditInput {
  // The other button that is the workout music now (find_workout_music, not this one); none: no other.
  std::optional<TriggerButton> other_workout_music;
  bool is_auto_on = false;
  std::string not_saved;  // a refused save or delete's line (settings::ui::get_not_saved_text); empty: none
};

struct TriggerEditView {
  std::string back;
  std::string not_saved;  // warn, under the header: SAVE or DELETE was refused, the edits stay; empty: none
  std::string unsaved;  // UNSAVED CHANGES, shown while is_dirty
  std::string save;
  bool is_dirty = false;
  bool can_save = false;
  std::string title;  // the label, or New trigger button
  std::string label_label;  // Label
  std::string label_value;  // the label, or Named after what it runs
  bool is_label_hint = false;  // the value in the hint style: none yet, or the default that follows Runs
  std::string runs_label;   // Runs
  std::string runs_value;   // the entity's name (its id when not known), or Not set
  std::string workout_title;  // Workout music
  std::string workout_line;   // Currently {0} / Instead of {0} / Shown during a session
  bool is_workout_on = false;
  std::string delete_text;  // DELETE TRIGGER BUTTON; empty: a new button, no delete
  std::string delete_question;  // Delete {0}? It stays… / Sessions will no longer start music.
  std::string delete_action;    // DELETE
  std::string discard_question;  // Discard changes?
  std::string discard_action;
  std::function<void()> on_back = {};
  std::function<void()> on_save = {};
  std::function<void()> on_label = {};
  std::function<void()> on_runs = {};
  std::function<void(bool is_on)> on_workout = {};
  std::function<void()> on_delete = {};
};

TriggerEditView make_trigger_edit_view(const TriggerDraft& draft, const TriggerEditInput& input);

// ---- A trigger tap (MUSIC's TRIGGERS, the media bar's WORKOUT MUSIC) ----

struct TriggerTapState {
  std::optional<journal::RecordId> id;  // the button tapped; none: no tap shows
  media::ui::TriggerTap phase = media::ui::TriggerTap::idle;
  shared::Error error = shared::Error::network_unreachable;  // failed: why
};

// How long a tap's outcome shows before the button is idle again.
inline constexpr uint32_t kTapDoneMs = 2'000;
inline constexpr uint32_t kTapFailedMs = 4'000;

// A tap's failure when Home Assistant is not connected (answered at once): logged out → auth_rejected, else
// network_unreachable; none when connected.
std::optional<shared::Error> get_offline_tap_error(::home_assistant::HaStatus status);

// The words of a tap: Sending… (dim), Done, or why it failed: in warn Can't reach Home Assistant (not connected, the
// socket dropped), Home Assistant didn't answer (connected, no answer in 10 s: timed_out), Home Assistant couldn't
// run it (refused, or no action); dim Log in to Home Assistant first (a to-do, not a fault).
media::ui::TapWords make_tap_words(const TriggerTapState& tap);

// MUSIC's TRIGGERS from the buttons shown: the workout music one with the music glyph, dim while Home Assistant is not
// connected, each tapped one in its own phase (taps: one per button, the latest last); the line says the latest shown
// tap's words.
media::ui::TriggersView make_triggers_view(const std::vector<TriggerButton>& buttons,
                                           const std::optional<journal::RecordId>& workout_music_id,
                                           const std::vector<TriggerTapState>& taps,
                                           ::home_assistant::HaStatus status);
// The media bar's trigger buttons, in the bar's order (GLOSSARY "Media bar"): the workout music one first, then the
// others in MUSIC's order, at most media::ui::kMaxBarTriggers.
std::vector<TriggerButton> get_bar_buttons(const std::vector<TriggerButton>& buttons,
                                           const std::optional<journal::RecordId>& workout_music_id);
// Their view (bar_buttons: get_bar_buttons'), as make_triggers_view's; the song's lines say the latest tap of one of
// them.
media::ui::BarTriggersView make_bar_triggers_view(const std::vector<TriggerButton>& bar_buttons,
                                                  const std::optional<journal::RecordId>& workout_music_id,
                                                  const std::vector<TriggerTapState>& taps,
                                                  ::home_assistant::HaStatus status);

}  // namespace trigger::ui
