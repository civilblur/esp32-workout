// The trigger buttons' views (trigger/ui/trigger_views.h): TriggerButtons.dc.html, TriggerEdit.dc.html, the TRIGGERS
// row of Music.dc.html and the WORKOUT MUSIC button of SessionSet.dc.html, with the mockups' sample data.
#include "trigger/ui/trigger_views.h"

#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "home_assistant/model/entity_domains.h"

using home_assistant::EntityOption;
using home_assistant::HaStatus;
using media::ui::TriggerTap;
using trigger::TriggerButton;
using trigger::ui::TriggerDraft;
using trigger::ui::TriggerEditView;
using trigger::ui::TriggerListView;
using trigger::ui::TriggerTapState;

namespace {

journal::RecordId make_id(uint8_t last) {
  journal::RecordId id;
  id.bytes.back() = last;
  return id;
}

EntityOption make_option(std::string_view entity_id, std::string_view name) {
  EntityOption option;
  option.entity_id = entity_id;
  option.name = name;
  return option;
}

TriggerButton make_gym() {
  return {.id = make_id(1), .label = "Gym playlist", .entity_id = "script.workout_playlist", .order = 0};
}
TriggerButton make_shuffle() {
  return {.id = make_id(2), .label = "Shuffle playlist", .entity_id = "script.shuffle_playlist", .order = 1};
}

std::vector<EntityOption> make_names() {
  return {make_option("script.shuffle_playlist", "Shuffle playlist"),
          make_option("script.workout_playlist", "Workout playlist")};
}

trigger::ui::TriggerListInput make_two(HaStatus status = HaStatus::connected) {
  return {.buttons = {make_gym(), make_shuffle()},
          .workout_music_id = make_id(1),
          .names = make_names(),
          .status = status,
          .is_auto_on = false};
}

}  // namespace

TEST_CASE("trigger views: the default label is the entity's name cut at a word boundary within 16") {
  CHECK(trigger::ui::make_default_label("Workout playlist") == "Workout playlist");  // 16: whole
  CHECK(trigger::ui::make_default_label("Living room lights") == "Living room");
  CHECK(trigger::ui::make_default_label("Morning workouts and more") == "Morning workouts");  // the cut is a boundary
  CHECK(trigger::ui::make_default_label("Supercalifragilistic lights") == "Supercalifragili");  // inside the word
  CHECK(trigger::ui::make_default_label("Evening lights  ") == "Evening lights");
  CHECK(trigger::ui::make_default_label("") == "");
  // Never half a character: "Kök" holds a two-byte ö.
  const std::string label = trigger::ui::make_default_label("Köksfläkt i köket");
  CHECK(label == "Köksfläkt i");
  CHECK(trigger::ui::make_default_label("Ööööööööööööö").size() == 16);
}

TEST_CASE("trigger views: Settings' Trigger buttons value") {
  CHECK(trigger::ui::make_trigger_buttons_row_text(0) == "None yet");
  CHECK(trigger::ui::make_trigger_buttons_row_text(1) == "1 button");
  CHECK(trigger::ui::make_trigger_buttons_row_text(2) == "2 buttons");
}

TEST_CASE("trigger views: RUNS lists the action domains, no None, states of scripts and automations only") {
  const home_assistant::PickerSpec spec = trigger::ui::make_trigger_picker_spec();
  CHECK(spec.title == "Runs");
  CHECK(spec.domains.size() == home_assistant::kActionDomains.size());
  CHECK_FALSE(spec.pinned_label.has_value());
  CHECK(spec.shows_states);
  REQUIRE(spec.is_state_shown);
  CHECK(spec.is_state_shown("script.x"));
  CHECK(spec.is_state_shown("automation.x"));
  CHECK_FALSE(spec.is_state_shown("scene.x"));
  CHECK_FALSE(spec.is_state_shown("button.x"));
}

TEST_CASE("trigger views: the list with two buttons, the workout music tagged, the switch uses it") {
  const TriggerListView view = trigger::ui::make_trigger_list_view(make_two());
  CHECK(view.title == "Trigger buttons");
  CHECK(view.log_in_line.empty());
  REQUIRE(view.rows.size() == 2);
  CHECK(view.rows[0].label == "Gym playlist");
  CHECK(view.rows[0].runs == "Runs Workout playlist");
  CHECK(view.rows[0].is_workout_music);
  CHECK(view.rows[1].runs == "Runs Shuffle playlist");  // the name repeats the default label: one rule
  CHECK_FALSE(view.rows[1].is_workout_music);
  CHECK(view.workout_tag == "Workout music");
  CHECK_FALSE(view.is_rows_dim);
  CHECK(view.empty_text.empty());
  CHECK(view.add_text == "Add trigger button");
  CHECK(view.can_add);
  CHECK_FALSE(view.is_add_primary);
  CHECK(view.auto_title == "Play workout music when a session starts");
  CHECK(view.auto_line == "Uses Gym playlist");
  CHECK_FALSE(view.is_auto_line_warn);
  CHECK_FALSE(view.is_auto_on);
  CHECK(view.can_switch_auto);
}

TEST_CASE("trigger views: names unread or Home Assistant away: the ids") {
  trigger::ui::TriggerListInput input = make_two();
  input.names.clear();
  const TriggerListView unread = trigger::ui::make_trigger_list_view(input);
  REQUIRE(unread.rows.size() == 2);
  CHECK(unread.rows[0].runs == "Runs script.workout_playlist");
  const TriggerListView away = trigger::ui::make_trigger_list_view(make_two(HaStatus::unreachable));
  REQUIRE(away.rows.size() == 2);
  CHECK(away.rows[0].runs == "Runs script.workout_playlist");
}

TEST_CASE("trigger views: logged out keeps the rows dim, the line and LOG IN above, no ADD, the switch as stored") {
  trigger::ui::TriggerListInput input = make_two(HaStatus::logged_out);
  input.is_auto_on = true;
  const TriggerListView view = trigger::ui::make_trigger_list_view(input);
  CHECK(view.log_in_line == "Log in to Home Assistant first");
  CHECK(view.log_in_action == "Log in");
  REQUIRE(view.rows.size() == 2);
  CHECK(view.is_rows_dim);
  CHECK(view.rows[0].runs == "Runs script.workout_playlist");
  CHECK_FALSE(view.can_add);
  CHECK(view.is_auto_on);
  CHECK(view.can_switch_auto);
}

TEST_CASE("trigger views: no buttons: the empty line, ADD the main action, the switch can't be turned on") {
  const TriggerListView view = trigger::ui::make_trigger_list_view({.status = HaStatus::connected});
  CHECK(view.rows.empty());
  CHECK(view.empty_text == "No trigger buttons yet");
  CHECK(view.is_add_primary);
  CHECK(view.auto_line == "No button is marked workout music");
  CHECK_FALSE(view.is_auto_line_warn);
  CHECK_FALSE(view.can_switch_auto);
}

TEST_CASE("trigger views: the switch left on with no marked button says why in warn and can be turned off") {
  trigger::ui::TriggerListInput input = make_two();
  input.workout_music_id.reset();
  input.is_auto_on = true;
  const TriggerListView view = trigger::ui::make_trigger_list_view(input);
  CHECK(view.auto_line == "No button is marked workout music");
  CHECK(view.is_auto_line_warn);
  CHECK(view.can_switch_auto);
  REQUIRE(view.rows.size() == 2);
  CHECK_FALSE(view.rows[0].is_workout_music);
}

TEST_CASE("trigger views: a new button's page: nothing to save until Runs is set, no delete") {
  TriggerDraft draft = trigger::ui::start_trigger_draft(std::nullopt, {});
  TriggerEditView view = trigger::ui::make_trigger_edit_view(draft, {.other_workout_music = make_gym()});
  CHECK(trigger::ui::is_new_trigger(draft));
  CHECK(view.title == "New trigger button");
  CHECK(view.label_label == "Label");
  CHECK(view.label_value == "Named after what it runs");
  CHECK(view.runs_label == "Runs");
  CHECK(view.runs_value == "Not set");
  CHECK(view.workout_title == "Workout music");
  CHECK(view.workout_line == "Currently Gym playlist");
  CHECK_FALSE(view.is_workout_on);
  CHECK_FALSE(view.is_dirty);
  CHECK_FALSE(view.can_save);
  CHECK(view.delete_text.empty());
  CHECK(view.save == "Save");
  CHECK(view.unsaved == "Unsaved changes");
  // No other holds it: the line says what it does.
  CHECK(trigger::ui::make_trigger_edit_view(draft, {}).workout_line == "Shown during a session");

  // RUNS picked: the label from the entity's name.
  trigger::ui::pick_trigger_entity(draft, make_option("script.shuffle_playlist", "Shuffle playlist"));
  view = trigger::ui::make_trigger_edit_view(draft, {.other_workout_music = make_gym()});
  CHECK(view.title == "Shuffle playlist");
  CHECK(view.label_value == "Shuffle playlist");
  CHECK(view.runs_value == "Shuffle playlist");
  CHECK(view.is_dirty);
  CHECK(view.can_save);
}

TEST_CASE("trigger views: the label follows the entity until it is the owner's own") {
  TriggerDraft draft = trigger::ui::start_trigger_draft(std::nullopt, {});
  trigger::ui::pick_trigger_entity(draft, make_option("scene.evening_lights", "Evening lights"));
  trigger::ui::pick_trigger_entity(draft, make_option("script.workout_playlist", "Living room lights"));
  CHECK(draft.button.label == "Living room");  // still the default: follows, cut within 16
  trigger::ui::set_trigger_label(draft, "Lights down please, now");
  CHECK(draft.button.label == "Lights down plea");  // the keyboard's cap
  trigger::ui::pick_trigger_entity(draft, make_option("scene.evening_lights", "Evening lights"));
  CHECK(draft.button.label == "Lights down plea");  // the owner's own stays
  trigger::ui::set_trigger_label(draft, "");
  CHECK(draft.button.label == "Evening lights");  // emptied: the name again
}

TEST_CASE("trigger views: the workout music switch's line and the delete questions") {
  // A saved button, not the workout music, while Gym playlist is.
  TriggerDraft draft = trigger::ui::start_trigger_draft(make_shuffle(), "Shuffle playlist");
  TriggerEditView view = trigger::ui::make_trigger_edit_view(draft, {.other_workout_music = make_gym()});
  CHECK(view.title == "Shuffle playlist");
  CHECK(view.workout_line == "Currently Gym playlist");
  CHECK(view.delete_text == "Delete trigger button");
  CHECK(view.delete_question == "Delete Shuffle playlist? It stays in Home Assistant.");
  CHECK(view.delete_action == "Delete");
  CHECK_FALSE(view.is_dirty);
  draft.button.is_workout_music = true;  // turned on, not saved: taken from the other
  view = trigger::ui::make_trigger_edit_view(draft, {.other_workout_music = make_gym()});
  CHECK(view.is_workout_on);
  CHECK(view.workout_line == "Instead of Gym playlist");
  CHECK(view.is_dirty);
  CHECK(view.can_save);

  // The workout music button's own page, auto workout music on.
  TriggerButton gym = make_gym();
  gym.is_workout_music = true;
  draft = trigger::ui::start_trigger_draft(gym, "Workout playlist");
  view = trigger::ui::make_trigger_edit_view(draft, {.is_auto_on = true});
  CHECK(view.workout_line == "Shown during a session");
  CHECK(view.runs_value == "Workout playlist");
  CHECK(view.delete_question == "Delete Gym playlist? Sessions will no longer start music.");
  CHECK(trigger::ui::make_trigger_edit_view(draft, {.is_auto_on = false}).delete_question ==
        "Delete Gym playlist? It stays in Home Assistant.");
  CHECK(view.discard_question == "Discard changes?");
  CHECK(view.discard_action == "Discard");
  // Its name unknown: the entity id.
  draft = trigger::ui::start_trigger_draft(gym, {});
  CHECK(trigger::ui::make_trigger_edit_view(draft, {}).runs_value == "script.workout_playlist");
}

TEST_CASE("trigger views: a tap's words") {
  TriggerTapState tap{.id = make_id(1), .phase = TriggerTap::sending};
  CHECK(trigger::ui::make_tap_words(tap).text == "Sending…");
  CHECK(trigger::ui::make_tap_words(tap).is_dim);
  tap.phase = TriggerTap::done;
  CHECK(trigger::ui::make_tap_words(tap).text == "Done");
  CHECK_FALSE(trigger::ui::make_tap_words(tap).is_warn);
  tap.phase = TriggerTap::failed;
  tap.error = shared::Error::network_unreachable;
  CHECK(trigger::ui::make_tap_words(tap).text == "Can't reach Home Assistant");
  CHECK(trigger::ui::make_tap_words(tap).is_warn);
  tap.error = shared::Error::remote_rejected;
  CHECK(trigger::ui::make_tap_words(tap).text == "Home Assistant couldn't run it");
  tap.error = shared::Error::unsupported;
  CHECK(trigger::ui::make_tap_words(tap).text == "Home Assistant couldn't run it");
  tap.error = shared::Error::auth_rejected;
  CHECK(trigger::ui::make_tap_words(tap).text == "Log in to Home Assistant first");
  CHECK(trigger::ui::make_tap_words({}).text.empty());
  CHECK(trigger::ui::get_offline_tap_error(HaStatus::connected) == std::nullopt);
  CHECK(trigger::ui::get_offline_tap_error(HaStatus::logged_out) == shared::Error::auth_rejected);
  CHECK(trigger::ui::get_offline_tap_error(HaStatus::unreachable) == shared::Error::network_unreachable);
  CHECK(trigger::ui::get_offline_tap_error(HaStatus::connecting) == shared::Error::network_unreachable);
}

TEST_CASE("trigger views: MUSIC's TRIGGERS: the glyph kind, the tapped one's phase, dim while away") {
  const std::vector<TriggerButton> buttons{make_gym(), make_shuffle()};
  media::ui::TriggersView view = trigger::ui::make_triggers_view(buttons, make_id(1), {}, HaStatus::connected);
  CHECK(view.title == "Triggers");
  REQUIRE(view.buttons.size() == 2);
  CHECK(view.buttons[0].label == "Gym playlist");
  CHECK(view.buttons[0].is_workout_music);
  CHECK_FALSE(view.buttons[1].is_workout_music);
  CHECK(view.buttons[0].tap == TriggerTap::idle);
  CHECK_FALSE(view.buttons[0].is_dim);
  CHECK(view.said.text.empty());

  view = trigger::ui::make_triggers_view(buttons, make_id(1), {.id = make_id(1), .phase = TriggerTap::sending},
                                         HaStatus::connected);
  CHECK(view.buttons[0].tap == TriggerTap::sending);
  CHECK(view.buttons[1].tap == TriggerTap::idle);
  CHECK(view.said.text == "Sending…");

  view = trigger::ui::make_triggers_view(buttons, std::nullopt, {}, HaStatus::unreachable);
  CHECK(view.buttons[0].is_dim);
  CHECK(view.buttons[1].is_dim);
  CHECK_FALSE(view.buttons[0].is_workout_music);

  // A tap on a button no longer shown says nothing.
  view = trigger::ui::make_triggers_view(buttons, make_id(1), {.id = make_id(9), .phase = TriggerTap::done},
                                         HaStatus::connected);
  CHECK(view.said.text.empty());
  CHECK(trigger::ui::make_triggers_view({}, std::nullopt, {}, HaStatus::connected).buttons.empty());
}

TEST_CASE("trigger views: the media bar's WORKOUT MUSIC button") {
  CHECK_FALSE(trigger::ui::make_workout_music_view(std::nullopt, {}, HaStatus::connected).is_shown);
  media::ui::WorkoutMusicView view = trigger::ui::make_workout_music_view(make_gym(), {}, HaStatus::connected);
  CHECK(view.is_shown);
  CHECK(view.button.label == "Gym playlist");
  CHECK(view.button.is_workout_music);
  CHECK(view.said.text.empty());
  view = trigger::ui::make_workout_music_view(
      make_gym(), {.id = make_id(1), .phase = TriggerTap::failed, .error = shared::Error::network_unreachable},
      HaStatus::connected);
  CHECK(view.button.tap == TriggerTap::failed);
  CHECK(view.said.text == "Can't reach Home Assistant");
  CHECK(view.said.is_warn);
  CHECK(trigger::ui::make_workout_music_view(make_gym(), {}, HaStatus::logged_out).button.is_dim);
}
