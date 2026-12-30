// Settings → HOME ASSISTANT (Notify action, Media player, Trigger buttons), the trigger buttons' pages, MUSIC's
// TRIGGERS row and the session's WORKOUT MUSIC button in the real app, on the demo Home Assistant (logged in unless
// said; the buttons Gym playlist → script.workout_playlist "Workout playlist", the workout music, and Shuffle
// playlist):
//   settings.home_assistant          the section: Notify action Phone, Media player Living room speaker, Playback
//                                    control and Volume control Same as media player, 2 buttons
//   settings.home_assistant.none     nothing chosen: None, None (the two media rows too), None yet
//   trigger.notify_picker            NotifyPicker.dc.html `list`: the line, None, Default notifier … Phone chosen
//   trigger.notify_picker.picked     Kitchen tablet picked: stored, the row says it
//   trigger.notify_picker.logged_out `logged out`: the line and LOG IN, no search
//   trigger.music_player_picker      ALL / ACTIVE / AVAILABLE with states; Kitchen picked and stored
//   trigger.volume_level_picker      Same as volume control pinned; Kitchen picked and stored as the Volume level
//   trigger.playback_control_picker  Same as media player pinned first; Kitchen picked: stored as media_control, the
//                                    row says it; Same as media player picked: empty again
//   trigger.volume_control_picker    Kitchen picked: stored as media_volume, the media player and control untouched
//   trigger.list                     TriggerButtons.dc.html `two`: Runs with the names, the tag, Uses Gym playlist
//   trigger.list.auto_on             the switch tapped on: stored in ha_settings
//   trigger.list.three               `three`: Lights down runs Evening lights
//   trigger.list.none_marked         `none marked`, the switch left on: the warn line, it can be turned off
//   trigger.list.empty               `none`: No trigger buttons yet, ADD the main action, the switch can't turn on
//   trigger.list.logged_out          `logged out`: the line and LOG IN above the dim rows (ids), no ADD
//   trigger.edit.new                 TriggerEdit.dc.html `new`: Not set, SAVE off, Currently Gym playlist
//   trigger.edit.runs_picker         RUNS: the action entities, only automations with a state, no None; the five
//                                    segments fit the row
//   trigger.edit.picked              `picked`: Evening lights picked, the label from it, UNSAVED CHANGES
//   trigger.edit.saved               SAVE: a third record, order 2; back on the list
//   trigger.edit.filled              `filled`: Shuffle playlist's page
//   trigger.edit.label               LABEL: the keyboard page with its 0/16 count, a longer label typed stops at
//                                    16 (16/16); DONE: the page has it, unsaved, in the label colour
//   trigger.edit.workout             `changed`: the switch on, Instead of Gym playlist; saved, the other unmarked
//   trigger.edit.discard             BACK with changes: Discard changes?
//   trigger.edit.confirm             `confirm`: Delete Shuffle playlist? It stays in Home Assistant.
//   trigger.edit.confirm_workout     `confirm workout`: auto workout music on, the workout music button
//   trigger.edit.deleted             DELETE: hidden, off the list
//   trigger.edit.save_failed         a full journal: a refused Notify pick, auto switch and DELETE each say so where
//                                    they were made; SAVE refused: the page keeps its edits and says why
//   music.triggers                   Music.dc.html `playing` with TRIGGERS
//   music.triggers.sending           `sending`: GYM PLAYLIST held, Sending…; a second tap on it sends nothing,
//                                    SHUFFLE PLAYLIST still sends on its own
//   music.triggers.done              `done`: the check, Done; idle again after 2 s
//   music.triggers.failed            `failed`: connected, no answer in 10 s: the warning glyph, Home Assistant
//                                    didn't answer
//   music.triggers.three             `three buttons`: 168 px each, the row scrolls
//   music.triggers.unreachable       `unreachable`: Can't reach Home Assistant in the song's place, the buttons dim;
//                                    a tap says why at once, nothing sent
//   music.triggers.logged_out        `logged out`: Log in to Home Assistant first; the tap says so, dim too
//   music.ha_player                  Home Assistant's player (the media source the device has): playing, the time
//                                    ticks without a redraw; Home Assistant gone: Can't reach Home Assistant
//   music.no_previous                `no previous`: the button hidden, its place kept
//   music.fixed_volume               `fixed volume`: the segments lit dim up to 45 %, 45 % dim, a tap sets nothing
//   session.media.workout_music      SessionSet.dc.html `idle`: the WORKOUT MUSIC button at the bar's end
//   session.media.workout_music_sending  `sending`: Gym playlist / Sending…
//   session.media.workout_music_done     `done`
//   session.media.workout_music_failed   `failed`: connected, no answer: Home Assistant didn't answer in warn
//   session.media.workout_music_unreachable  `unreachable`: the warn line, the button dim
//   session.media.workout_music_none     `none marked`: no button
//   session.media.auto_workout_music     auto workout music on: the first set of a new session runs it once, the
//                                        bar shows Gym playlist / Sending… then Done (R44); the second set does not
//   session.media.auto_workout_music_unreachable  Home Assistant away at the first set: the bar says Can't reach
//                                        Home Assistant, nothing sent, not tried again
//   session.media.auto_workout_music_pulled  a running session of Routine B pulled from the server (the web logged
//                                        its first set): LOG on the board joins it, nothing runs
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "demo/demo_home_assistant.h"
#include "history/service/training_store.h"
#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/service/ha_service.h"
#include "journal/model/record.h"
#include "routines/model/routine.h"
#include "session/model/session_record.h"
#include "local_time/model/stockholm_time.h"
#include "lvgl.h"
#include "media/port/media_source.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_finger.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "trigger/model/trigger_record.h"
#include "ui_kit/icons.h"
#include "ui_kit/keyboard_keys.h"
#include "ui_kit/text_case.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

constexpr int64_t kAnswerMs = 400;  // the demo's reply (300 ms) and the jobs after it

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("triggers: " + what);
}

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }
void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }
void expect_no_text(std::string_view text) { expect(!is_shown(text), "'" + std::string(text) + "' shows"); }

// Every visible label whose text is exactly `text`, on the active screen and the top layer, in tree order.
// (As shown: the label, button and title roles show it upper case, as app::find_label_centre knows.)
void collect_labels(lv_obj_t* obj, std::string_view text, std::vector<lv_obj_t*>& found) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
  if (lv_obj_check_type(obj, &lv_label_class)) {
    const std::string_view shown = lv_label_get_text(obj);
    if (shown == text || shown == ui_kit::to_upper_latin1(text)) found.push_back(obj);
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    collect_labels(lv_obj_get_child(obj, static_cast<int32_t>(index)), text, found);
  }
}
std::vector<lv_obj_t*> find_labels(std::string_view text) {
  std::vector<lv_obj_t*> found;
  collect_labels(lv_screen_active(), text, found);
  collect_labels(lv_layer_top(), text, found);
  return found;
}

lv_area_t area_of(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

bool has_color(lv_obj_t* label, lv_color_t color) {
  return lv_color_eq(lv_obj_get_style_text_color(label, LV_PART_MAIN), color);
}

// A button page's value row's value label (trigger_pages' add_value_row: the title's column, then the value).
lv_obj_t* get_row_value(std::string_view title) {
  const std::vector<lv_obj_t*> titles = find_labels(title);
  if (titles.empty()) return nullptr;
  lv_obj_t* row = lv_obj_get_parent(lv_obj_get_parent(titles.front()));
  return row != nullptr && lv_obj_get_child_count(row) > 1 ? lv_obj_get_child(row, 1) : nullptr;
}

void settle(int64_t ms = 20) {
  advance_sim_app(ms);
  lv_obj_update_layout(lv_screen_active());
}

bool tap(std::string_view text, int64_t ms = 20) {
  if (!tap_sim_text(text)) return false;
  settle(ms);
  return true;
}

// The last label of `text` (the picker's layer is searched after the screen) taps its clickable parent.
bool tap_last(std::string_view text, int64_t ms = 20) {
  const std::vector<lv_obj_t*> labels = find_labels(text);
  lv_obj_t* at = labels.empty() ? nullptr : labels.back();
  while (at != nullptr && !lv_obj_has_flag(at, LV_OBJ_FLAG_CLICKABLE)) at = lv_obj_get_parent(at);
  if (at == nullptr) {
    set_sim_scenario_failed("triggers: nothing to tap at '" + std::string(text) + "'");
    return false;
  }
  lv_obj_send_event(at, LV_EVENT_CLICKED, nullptr);
  settle(ms);
  return true;
}

void check_page(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

void check_tab(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_tab_layout(what);
}

// ---- The records ----

journal::RecordId make_trigger_id(uint8_t number) {
  journal::RecordId id;
  id.bytes.fill(0x7e);
  id.bytes.back() = number;
  return id;
}

journal::Record make_trigger_record(uint8_t number, std::string label, std::string entity_id, int32_t order,
                                    bool is_workout_music, int64_t changed_at_ms = 1) {
  journal::Record record;
  record.id = make_trigger_id(number);
  record.kind = journal::RecordKind::trigger;
  record.changed_at_ms = changed_at_ms;
  record.data = trigger::encode_trigger({.id = record.id,
                                         .label = std::move(label),
                                         .entity_id = std::move(entity_id),
                                         .order = order,
                                         .is_workout_music = is_workout_music});
  return record;
}

journal::Record make_gym(bool is_workout_music = true) {
  return make_trigger_record(1, "Gym playlist", "script.workout_playlist", 0, is_workout_music);
}
journal::Record make_shuffle() {
  return make_trigger_record(2, "Shuffle playlist", "script.shuffle_playlist", 1, false);
}
journal::Record make_lights() { return make_trigger_record(3, "Lights down", "scene.evening_lights", 2, false); }

home_assistant::EntityOption make_option(std::string_view entity_id, std::string_view name) {
  home_assistant::EntityOption option;
  option.entity_id = entity_id;
  option.name = name;
  return option;
}

struct HaChoice {
  bool has_player = false;  // the living room speaker
  bool has_notify = false;  // notify.mobile_app_phone
  bool is_auto_on = false;
  bool is_notify_alarm = false;  // the rest alarm on Home Assistant is Notify (its page holds the Notify action row)
};

journal::Record make_ha_settings(const HaChoice& choice) {
  home_assistant::HaSettings settings;
  if (choice.has_player) settings.media_player = make_option("media_player.living_room", "Living room speaker");
  if (choice.has_notify) settings.notify_action = "notify.mobile_app_phone";
  settings.auto_workout_music = choice.is_auto_on;
  if (choice.is_notify_alarm) settings.ha_rest_alarm = home_assistant::HaRestAlarm::notify;
  journal::Record record;
  record.id = *journal::RecordId::parse_hex(home_assistant::kHaSettingsId);
  record.kind = journal::RecordKind::ha_settings;
  record.changed_at_ms = 1;
  record.data = home_assistant::encode_ha_settings(settings);
  return record;
}

struct Start {
  bool is_logged_in = true;
  bool is_reachable = true;
  bool has_media = true;  // the demo player; false: Home Assistant's (the device's source)
  HaChoice choice = {};
  std::vector<journal::Record> triggers = {make_gym(), make_shuffle()};
  std::optional<int32_t> running_minutes_ago = {};
  bool is_journal_full = false;  // every save refused (no room)
};

AppStart make_start(const Start& start) {
  AppStart app{.has_media = start.has_media,
               .running_minutes_ago = start.running_minutes_ago,
               .is_journal_full = start.is_journal_full,
               .ha = {.is_logged_in = start.is_logged_in, .is_reachable = start.is_reachable}};
  app.extra_records = start.triggers;
  app.extra_records.push_back(make_ha_settings(start.choice));
  return app;
}

home_assistant::HaSettings get_stored_settings() {
  const history::TrainingStore* training = get_sim_training();
  return home_assistant::read_ha_settings(training != nullptr ? training->get_state().ha_settings : std::nullopt);
}

std::vector<trigger::TriggerButton> get_stored_triggers() {
  return trigger::make_trigger_list(get_sim_training()->get_state());
}

size_t count_calls() { return get_sim_home_assistant()->get_service_calls().size(); }

// Home Assistant away: the first try says `connecting`, then `unreachable` stays through every retry (R43). Waits for
// it, so the shot shows the steady unreachable state.
void wait_unreachable() {
  const auto status = [] { return get_sim_ha_service()->get_status(); };
  for (int step = 0; step < 400 && status() != home_assistant::HaStatus::unreachable; ++step) advance_sim_app(50);
  settle();
  expect(status() == home_assistant::HaStatus::unreachable, "Home Assistant is not unreachable");
}

// ---- Settings → HOME ASSISTANT ----

// SETTINGS → Media (a group, GLOSSARY "Settings group"): PLAYER, VOLUME, then Trigger buttons; its page's column
// scrolled to its foot when asked.
void open_ha_section(const Start& start, bool is_scrolled = false) {
  start_sim_app(make_start(start));
  tap("SETTINGS");
  tap("Media");
  if (is_scrolled) {
    lv_obj_t* column = lv_obj_get_child(lv_screen_active(), 2);
    lv_obj_scroll_to_y(column, lv_obj_get_scroll_y(column) + lv_obj_get_scroll_bottom(column), LV_ANIM_OFF);
    settle();
  }
}

void open_settings_section() {
  open_ha_section({.choice = {.has_player = true, .has_notify = true}});
  expect_text("Media");
  expect_text("Media player");
  expect_text("Living room speaker");
  expect_text("Playback control");
  expect_text("Volume control");
  expect_text("Volume level");
  expect(find_labels("Same as media player").size() == 2, "the two media rows don't say Same as media player");
  expect_text("Same as volume control");
  expect_no_text("Notify action");  // owner 2026-12-29: on the rest alarm's page now
  check_page("settings media");
  lv_obj_t* column = lv_obj_get_child(lv_screen_active(), 2);
  lv_obj_scroll_to_y(column, lv_obj_get_scroll_bottom(column), LV_ANIM_OFF);
  settle();
  expect_text("Trigger buttons");
  expect_text("2 buttons");
}

void open_settings_section_none() {
  open_ha_section({.triggers = {}}, true);
  expect_text("None yet");
  expect_text("None");
  expect_no_text("Same as media player");  // no media player: no music controls
  expect_no_text("Same as volume control");
  check_page("settings media none");
}

// The Notify action row on the Rest alarm on Home Assistant page (owner 2026-12-29), its alarm set to Notify.
void open_notify_picker(Start start) {
  start.choice.is_notify_alarm = true;
  start_sim_app(make_start(start));
  tap("SETTINGS");
  tap("Rest alarm");
  tap("On Home Assistant", 100);
  tap("Notify action", kAnswerMs);
}

void open_notify_list() {
  open_notify_picker({.choice = {.has_notify = true}});
  expect_text("Gets the rest alarm when it is set to Notify.");
  expect_text("Default notifier");
  expect_text("notify.notify");
  expect_text("Kitchen tablet");
  expect_text("Persistent notification");
  expect_text("Phone");
  expect_text("notify.mobile_app_phone");
  expect_text("Search");
  // Sorted by name (measured at their ids: None and Phone are also SETTINGS' rows under the layer).
  const auto y_of = [](std::string_view text) { return app::find_label_centre(text).value_or(lv_point_t{0, 0}).y; };
  expect(y_of("notify.notify") < y_of("notify.mobile_app_kitchen_tablet") &&
             y_of("notify.mobile_app_kitchen_tablet") < y_of("notify.persistent_notification") &&
             y_of("notify.persistent_notification") < y_of("notify.mobile_app_phone"),
         "the notify actions are not sorted by name");
}

void open_notify_picked() {
  open_notify_picker({.choice = {.has_notify = true}});
  tap("Kitchen tablet", 200);
  expect(get_stored_settings().notify_action == std::optional<std::string>("notify.mobile_app_kitchen_tablet"),
         "the notify action is not stored");
  expect_text("Kitchen tablet");
  expect_no_text("Phone");
  check_page("settings notify picked");
}

void open_notify_logged_out() {
  open_notify_picker({.is_logged_in = false});
  expect_text("Log in to Home Assistant first");
  expect_text("Log in");
  expect_text("Gets the rest alarm when it is set to Notify.");
  expect_no_text("Search");
  // The intro keeps its own gap above the list with the search part hidden (UX 13): the list state's 16 px.
  const std::vector<lv_obj_t*> intro = find_labels("Gets the rest alarm when it is set to Notify.");
  const std::vector<lv_obj_t*> none = find_labels("None");
  if (!intro.empty() && !none.empty()) {
    const int32_t gap = area_of(none.back()).y1 - area_of(intro.back()).y2;
    expect(gap >= 16, "the intro is " + std::to_string(gap) + " px above None");
  }
}

void open_music_player_picker() {
  open_ha_section({});
  tap("Media player", kAnswerMs);
  expect_text("All");
  expect_text("Active");
  expect_text("Available");
  expect_text("Living room speaker");
  expect_text("Playing");
  expect_text("Kitchen");
  tap("Kitchen", 200);
  const std::optional<home_assistant::EntityOption> player = get_stored_settings().media_player;
  expect(player && player->entity_id == "media_player.kitchen" && player->name == "Kitchen",
         "the music player is not stored");
  expect_text("Kitchen");
  // The shot: the picker open.
  tap("Media player", kAnswerMs);
}

void open_media_entity_picker(std::string_view row, bool is_control) {
  open_ha_section({.choice = {.has_player = true}});
  tap(row, kAnswerMs);
  expect_text("Same as media player");
  expect_text("Living room speaker");
  expect_text("Kitchen");
  tap("Kitchen", 200);
  const home_assistant::HaSettings stored = get_stored_settings();
  const std::optional<home_assistant::EntityOption>& entity = is_control ? stored.media_control : stored.media_volume;
  expect(entity && entity->entity_id == "media_player.kitchen" && entity->name == "Kitchen",
         std::string(row) + " is not stored");
  expect(!(is_control ? stored.media_volume : stored.media_control).has_value(), "the other media row changed");
  expect(stored.media_player && stored.media_player->entity_id == "media_player.living_room",
         "the media player changed");
  expect_text("Kitchen");
  if (is_control) {
    tap(row, kAnswerMs);
    tap_last("Same as media player", 200);  // the picker's pinned row (the Volume control row says it too)
    expect(!get_stored_settings().media_control.has_value(), "Same as media player did not empty it");
  }
  // The shot: the picker open.
  tap(row, kAnswerMs);
}

void open_playback_control_picker() { open_media_entity_picker("Playback control", true); }
void open_volume_control_picker() { open_media_entity_picker("Volume control", false); }

// GLOSSARY "Volume level": Same as volume control pinned first, over the entity it stands for (the media player here).
void open_volume_level_picker() {
  open_ha_section({.choice = {.has_player = true}});
  tap("Volume level", kAnswerMs);
  expect_text("Same as volume control");
  expect_text("Kitchen");
  tap("Kitchen", 200);
  const std::optional<home_assistant::EntityOption> level = get_stored_settings().media_volume_level;
  expect(level && level->entity_id == "media_player.kitchen", "the volume level is not stored");
  expect(!get_stored_settings().media_volume.has_value(), "the volume control changed");
  expect_text("Kitchen");
  // The shot: the picker open.
  tap("Volume level", kAnswerMs);
}

// ---- The trigger buttons page ----

void open_list_page(const Start& start) {
  open_ha_section(start, true);
  tap("Trigger buttons", kAnswerMs);  // the names' fetch answers
}

void open_list() {
  open_list_page({});
  expect_text("Trigger buttons");
  expect_text("Gym playlist");
  expect_text("Runs Workout playlist");
  expect_text("Workout music");  // the tag (upper-cased by its role)
  expect_text("Shuffle playlist");
  expect_text("Runs Shuffle playlist");
  expect_text("Add trigger button");
  expect_text("Play workout music when a session starts");
  expect_text("Uses Gym playlist");
  check_page("trigger list");
}

void open_list_auto_on() {
  open_list_page({});
  tap("Play workout music when a session starts", 200);
  expect(get_stored_settings().auto_workout_music, "auto workout music is not stored");
  expect_text("Uses Gym playlist");
  check_page("trigger list auto on");
}

void open_list_three() {
  open_list_page({.triggers = {make_gym(), make_shuffle(), make_lights()}});
  expect_text("Lights down");
  expect_text("Runs Evening lights");
  check_page("trigger list three");
}

void open_list_none_marked() {
  open_list_page({.choice = {.is_auto_on = true}, .triggers = {make_gym(false), make_shuffle()}});
  expect_text("No button is marked workout music");
  expect_no_text("Workout music");
  tap("Play workout music when a session starts", 200);
  expect(!get_stored_settings().auto_workout_music, "the switch can't be turned off");
  // The shot: left on.
  open_list_page({.choice = {.is_auto_on = true}, .triggers = {make_gym(false), make_shuffle()}});
  check_page("trigger list none marked");
}

void open_list_empty() {
  open_list_page({.triggers = {}});
  expect_text("No trigger buttons yet");
  expect_text("Add trigger button");
  expect_text("No button is marked workout music");
  expect(find_sim_tap_target("Play workout music when a session starts") == nullptr,
         "the switch takes a tap with no workout music button");
  check_page("trigger list empty");
}

void open_list_logged_out() {
  open_list_page({.is_logged_in = false});
  expect_text("Log in to Home Assistant first");
  expect_text("Log in");
  expect_text("Gym playlist");
  expect_text("Runs script.workout_playlist");
  expect_no_text("Add trigger button");
  expect_text("Play workout music when a session starts");
  check_page("trigger list logged out");
}

// ---- A trigger button's page ----

void open_new() {
  open_list_page({});
  tap("Add trigger button");
  expect_text("New trigger button");
  expect_text("Named after what it runs");
  expect_text("Not set");
  expect_text("Currently Gym playlist");
  expect_no_text("Delete trigger button");
  expect_no_text("Unsaved changes");
  check_page("trigger edit new");
}

void open_runs_picker() {
  open_new();
  tap("Runs", kAnswerMs);
  expect_text("Evening lights");  // the first rows, by name (the rest scroll)
  expect_text("Open blinds");
  expect_text("Restart speaker");
  expect_no_text("None");
  expect_text("On");  // the automation's state; a script's, a scene's and a button's are not shown
  expect_no_text("Off");
  expect_no_text("Unknown");
  // The five segments fit inside the layer's row, BUTTON whole (UX 2).
  const std::vector<lv_obj_t*> button = find_labels("Button");
  expect(!button.empty(), "no Button segment");
  if (!button.empty()) {
    const int32_t right = area_of(button.back()).x2;
    expect(right <= lv_display_get_horizontal_resolution(nullptr) - 28,
           "the Button segment ends at x " + std::to_string(right));
  }
}

void open_picked() {
  open_runs_picker();
  tap("Evening lights", 100);
  expect_text("Evening lights");
  expect_text("Unsaved changes");
  expect_no_text("Not set");
  // The label from Runs follows it by itself: the hint's colour, not the label colour (UX 11).
  lv_obj_t* value = get_row_value("Label");
  expect(value != nullptr && !has_color(value, ui_kit::kColorLabel), "the default label is in the label colour");
  check_page("trigger edit picked");
}

void open_saved() {
  open_picked();
  tap("Save", 300);
  const std::vector<trigger::TriggerButton> buttons = get_stored_triggers();
  expect(buttons.size() == 3, std::to_string(buttons.size()) + " buttons stored, not 3");
  if (buttons.size() == 3) {
    expect(buttons[2].label == "Evening lights" && buttons[2].entity_id == "scene.evening_lights" &&
               buttons[2].order == 2 && !buttons[2].is_workout_music,
           "the new button is not stored last as picked");
  }
  expect_text("Trigger buttons");
  expect_text("Runs Evening lights");
  check_page("trigger edit saved");
}

void open_button(const Start& start, std::string_view label) {
  open_list_page(start);
  tap(label);
}

void open_filled() {
  open_button({}, "Shuffle playlist");
  expect_text("Shuffle playlist");
  expect_text("Label");
  expect_text("Runs");
  expect_text("Currently Gym playlist");
  expect_text("Delete trigger button");
  expect_no_text("Unsaved changes");
  check_page("trigger edit filled");
}

void open_label() {
  open_button({}, "Shuffle playlist");
  tap("Label");
  expect_text("Shuffle playlist");  // the field starts with the label
  expect_text("16/16");
  std::vector<SimStep> steps;
  for (int count = 0; count < 16; ++count) {
    steps.push_back({.tap_key = std::string(ui_kit::kKeyBackspace), .wait_ms = 20});
  }
  run_sim_walk(steps);
  settle();
  expect_text("0/16");
  steps.clear();
  steps.push_back({.tap_key = std::string(ui_kit::kKeyShift), .wait_ms = 20});  // a capital, one key long
  steps.push_back({.type_text = "L", .wait_ms = 20});
  steps.push_back({.type_text = "iving room lights", .wait_ms = 100});
  run_sim_walk(steps);
  settle();
  expect_text("Living room ligh");  // the keyboard stops at 16
  expect_no_text("Living room lights");
  expect_text("16/16");
  check_page("trigger edit label typing");
  const SimStep done{.tap_key = "Done", .wait_ms = 100};
  run_sim_walk(std::span<const SimStep>(&done, 1));
  settle();
  expect_text("Living room ligh");
  expect_text("Unsaved changes");
  // The owner's own label in the label colour; a default one stays in the hint's (UX 11).
  lv_obj_t* own = get_row_value("Label");
  expect(own != nullptr && has_color(own, ui_kit::kColorLabel), "the own label is not in the label colour");
  check_page("trigger edit label");
}

void open_workout() {
  open_button({}, "Shuffle playlist");
  tap("Workout music", 100);
  expect_text("Instead of Gym playlist");
  expect_text("Unsaved changes");
  check_page("trigger edit workout");
  tap("Save", 300);
  const std::optional<trigger::TriggerButton> workout_music =
      trigger::find_workout_music(get_sim_training()->get_state());
  expect(workout_music && workout_music->label == "Shuffle playlist", "Shuffle playlist is not the workout music");
  for (const trigger::TriggerButton& button : get_stored_triggers()) {
    expect(button.label == "Shuffle playlist" || !button.is_workout_music, "the other is still marked");
  }
  expect_text("Uses Shuffle playlist");
  // The shot: the page with the switch on, not saved.
  open_button({}, "Shuffle playlist");
  tap("Workout music", 100);
}

void open_discard() {
  open_button({}, "Shuffle playlist");
  tap("Workout music", 100);
  tap("Back", 100);
  expect_text("Discard changes?");
  expect_text("Discard");
}

void open_confirm() {
  open_button({}, "Shuffle playlist");
  tap("Delete trigger button", 100);
  expect_text("Delete Shuffle playlist? It stays in Home Assistant.");
}

void open_confirm_workout() {
  open_button({.choice = {.is_auto_on = true}}, "Gym playlist");
  expect_text("Shown during a session");
  tap("Delete trigger button", 100);
  expect_text("Delete Gym playlist? Sessions will no longer start music.");
}

void open_deleted() {
  open_confirm();
  tap("Delete", 300);
  const std::vector<trigger::TriggerButton> buttons = get_stored_triggers();
  expect(buttons.size() == 1 && buttons[0].label == "Gym playlist", "Shuffle playlist is still shown");
  expect_text("Trigger buttons");
  expect_no_text("Shuffle playlist");
  check_page("trigger edit deleted");
}

// A full journal: each refused write says so where it was made (I1, UX 4).
void open_save_failed() {
  open_ha_section({.choice = {.has_player = true}, .is_journal_full = true});
  tap("Media player", kAnswerMs);
  tap("Kitchen", 300);
  expect(get_stored_settings().media_player && get_stored_settings().media_player->entity_id ==
                                                   "media_player.living_room",
         "the refused pick is stored");
  expect_text("Not saved. Try again");  // under the Media group's VOLUME, in the first screen
  expect_text("Living room speaker");   // the row shows the record's again
  lv_obj_t* column = lv_obj_get_child(lv_screen_active(), 2);
  lv_obj_scroll_to_y(column, lv_obj_get_scroll_bottom(column) + lv_obj_get_scroll_y(column), LV_ANIM_OFF);
  settle();
  tap("Trigger buttons", kAnswerMs);
  expect_no_text("Not saved. Try again");
  tap("Play workout music when a session starts", 300);
  expect(!get_stored_settings().auto_workout_music, "the refused switch is stored");
  expect_text("Not saved. Try again");
  tap("Shuffle playlist", 100);
  expect_no_text("Not saved. Try again");
  tap("Delete trigger button", 100);
  tap("Delete", 300);
  expect(get_stored_triggers().size() == 2, "the refused delete hid the button");
  expect_text("Not saved. Try again");
  expect_text("Delete trigger button");  // still the button's page
  tap("Workout music", 100);
  tap("Save", 300);
  expect_text("Not saved. Try again");
  expect_text("Unsaved changes");
  expect_text("Instead of Gym playlist");  // the edits stay
  expect(!get_stored_triggers().empty() && !get_stored_triggers()[1].is_workout_music, "the refused save is stored");
  const std::vector<lv_obj_t*> line = find_labels("Not saved. Try again");
  expect(!line.empty() && has_color(line.back(), ui_kit::kColorWarn), "the line is not in warn");
  check_page("trigger edit save failed");
}

// ---- MUSIC ----

void open_music(const Start& start) {
  start_sim_app(make_start(start));
  tap("MUSIC");
}

void open_music_triggers() {
  open_music({});
  expect_text("Triggers");
  expect_text("GYM PLAYLIST");
  expect_text("SHUFFLE PLAYLIST");
  expect_text("Midnight City");
  check_tab("music triggers");
}

void open_music_sending() {
  open_music({});
  get_sim_home_assistant()->reply_delay_ms = 60'000;  // the answer comes after the shot
  tap("GYM PLAYLIST", 100);
  expect_text("Sending…");
  expect(count_calls() == 1, std::to_string(count_calls()) + " calls, not 1");
  expect(find_sim_tap_target("GYM PLAYLIST") == nullptr, "the held button takes a second tap");
  if (count_calls() > 0) {
    expect(get_sim_home_assistant()->get_service_calls()[0] == "script.turn_on script.workout_playlist",
           "the call is " + get_sim_home_assistant()->get_service_calls()[0]);
  }
  // The other button sends on its own (UX 7).
  tap("SHUFFLE PLAYLIST", 100);
  expect(count_calls() == 2, std::to_string(count_calls()) + " calls after the second button, not 2");
  expect(find_sim_tap_target("SHUFFLE PLAYLIST") == nullptr, "the second held button takes a tap");
  expect_text("Sending…");
  check_tab("music triggers sending");
}

void open_music_done() {
  open_music({});
  tap("SHUFFLE PLAYLIST", kAnswerMs);
  expect_text("Done");
  expect_no_text("Sending…");
  advance_sim_app(2'500);
  settle();
  expect_no_text("Done");
  // The shot: just answered.
  tap("GYM PLAYLIST", kAnswerMs);
  expect_text("Done");
  check_tab("music triggers done");
}

void open_music_failed() {
  open_music({});
  get_sim_home_assistant()->answers_calls = false;
  tap("GYM PLAYLIST", 100);
  expect_text("Sending…");
  advance_sim_app(10'100);
  settle();
  expect_text("Home Assistant didn't answer");  // connected: not "can't reach" (UX 5)
  expect_no_text("Can't reach Home Assistant");
  // Failed shows 4 s, then idle.
  advance_sim_app(4'100);
  settle();
  expect_no_text("Home Assistant didn't answer");
  tap("GYM PLAYLIST", 100);
  advance_sim_app(10'100);
  settle();
  check_tab("music triggers failed");
}

void open_music_three() {
  open_music({.triggers = {make_gym(), make_shuffle(), make_lights()}});
  expect_text("Triggers");
  expect(is_shown(ui_kit::kIconBolt), "no bolt glyph");
  check_tab("music triggers three");
}

void open_music_unreachable() {
  open_music({.is_reachable = false, .has_media = false, .choice = {.has_player = true}});
  wait_unreachable();
  expect_text("Can't reach Home Assistant");
  expect_no_text("Music controls come with Home Assistant");
  tap("GYM PLAYLIST", 100);
  expect(count_calls() == 0, "a call was sent to an unreachable Home Assistant");
  check_tab("music triggers unreachable");
}

void open_music_logged_out() {
  open_music({.is_logged_in = false, .has_media = false, .choice = {.has_player = true}});
  expect_text("Log in to Home Assistant first");
  tap("GYM PLAYLIST", 100);
  expect(count_calls() == 0, "a call was sent while logged out");
  // The TRIGGERS line says it too, dim like the song's place (UX 8): the last of the two.
  const std::vector<lv_obj_t*> said = find_labels("Log in to Home Assistant first");
  expect(said.size() == 2, std::to_string(said.size()) + " lines say log in, not 2");
  if (!said.empty()) expect(!has_color(said.back(), ui_kit::kColorWarn), "the TRIGGERS line is in warn");
  check_tab("music triggers logged out");
}

// MUSIC's position label: the controls row's left side's first child.
std::string get_position_text() {
  lv_obj_t* music = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 1), 0);
  lv_obj_t* label = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(music, 1), 0), 0);
  return label != nullptr ? lv_label_get_text(label) : std::string();
}

void open_music_ha_player() {
  open_music({.has_media = false, .choice = {.has_player = true}, .triggers = {}});
  expect_text("Playing");
  expect_text("MIDNIGHT CITY");
  expect_text("M83");
  // The time ticks between the player's reports (MediaSource::on_position), with no report coming.
  const std::string before = get_position_text();
  advance_sim_app(2'000);
  settle();
  expect(get_position_text() != before, "the time did not tick: '" + before + "'");
  // Home Assistant goes: the status reaches MUSIC through AppPorts::on_ha_status (HaMediaSource::set_status).
  get_sim_home_assistant()->drop_connection();
  wait_unreachable();
  expect_text("Can't reach Home Assistant");
  expect_no_text("Playing");
  check_tab("music ha player unreachable");
}

// Home Assistant's player with fewer supported features (the demo's speaker without one bit).
void open_ha_player_without(uint32_t feature) {
  open_music({.has_media = false, .choice = {.has_player = true}, .triggers = {}});
  std::string state = get_sim_home_assistant()->entity_states.at("media_player.living_room");
  const std::string features = "\"supported_features\":16437";
  const size_t at = state.find(features);
  if (at != std::string::npos) {
    state.replace(at, features.size(), "\"supported_features\":" + std::to_string(16437 - feature));
  }
  get_sim_home_assistant()->send_entity_state("media_player.living_room", state);
  advance_sim_app(kAnswerMs);
  settle();
  expect_text("MIDNIGHT CITY");
}

void open_no_previous() {
  open_ha_player_without(16);
  const media::MediaState player = get_sim_media()->get_state();
  expect(!player.can_previous && player.can_set_volume, "the player still says it has previous");
  check_tab("music no previous");
}

void open_fixed_volume() {
  open_ha_player_without(4);
  const media::MediaState player = get_sim_media()->get_state();
  expect(player.can_previous && !player.can_set_volume, "the player still takes volume_set");
  expect_text("45 %");
  check_tab("music fixed volume");
}

// ---- The session's WORKOUT MUSIC ----

void open_session(const Start& start) {
  Start running = start;
  running.running_minutes_ago = 5;
  start_sim_app(make_start(running));
  tap("Routine B");
}

void open_bar() {
  open_session({});
  expect_text("Midnight City");
  expect(is_shown(ui_kit::kIconQueueMusic), "no WORKOUT MUSIC button");
}

void open_bar_sending() {
  open_session({});
  get_sim_home_assistant()->reply_delay_ms = 60'000;
  tap(ui_kit::kIconQueueMusic, 100);
  expect_text("Gym playlist");
  expect_text("Sending…");
  expect(count_calls() == 1, "no call sent");
}

void open_bar_done() {
  open_session({});
  tap(ui_kit::kIconQueueMusic, kAnswerMs);
  expect_text("Gym playlist");
  expect_text("Done");
  advance_sim_app(2'500);
  settle();
  expect_text("Midnight City");
  tap(ui_kit::kIconQueueMusic, kAnswerMs);  // the shot
}

void open_bar_failed() {
  open_session({});
  get_sim_home_assistant()->answers_calls = false;
  tap(ui_kit::kIconQueueMusic, 100);
  advance_sim_app(10'100);
  settle();
  expect_text("Home Assistant didn't answer");  // both lines, wrapped: the warning glyph on the button names it
}

void open_bar_unreachable() {
  open_session({.is_reachable = false, .has_media = false, .choice = {.has_player = true}});
  wait_unreachable();
  expect_text("Can't reach Home Assistant");
  expect(is_shown(ui_kit::kIconQueueMusic), "the button is gone while Home Assistant is away");
}

void open_bar_none() {
  open_session({.triggers = {make_gym(false), make_shuffle()}});
  expect(!is_shown(ui_kit::kIconQueueMusic), "a WORKOUT MUSIC button with none marked");
}

void open_auto_workout_music() {
  start_sim_app(make_start({.choice = {.is_auto_on = true}}));
  tap("Routine B");
  expect(count_calls() == 0, "a call before any set");
  get_sim_home_assistant()->reply_delay_ms = 5'000;  // the answer comes after the second set, within 10 s
  tap("Log set 1", 100);
  expect(count_calls() == 1, std::to_string(count_calls()) + " calls after the first set, not 1");
  if (count_calls() > 0) {
    expect(get_sim_home_assistant()->get_service_calls()[0] == "script.turn_on script.workout_playlist",
           "the first set ran " + get_sim_home_assistant()->get_service_calls()[0]);
  }
  // The bar shows the run as a WORKOUT MUSIC tap (R44).
  expect_text("Gym playlist");
  expect_text("Sending…");
  advance_sim_app(1'200);  // LOG's hold-off
  settle();
  tap("Log set 2", 100);
  expect(count_calls() == 1, "the second set ran it again");
  // The shot: the answer, Done (shown 2 s).
  for (int step = 0; step < 500 && !is_shown("Done"); ++step) advance_sim_app(50);
  settle();
  expect_text("Done");
  expect_no_text("Sending…");
}

// Home Assistant away at the first set: the bar says why, once; nothing sent, not tried again (R44).
void open_auto_workout_music_unreachable() {
  start_sim_app(make_start({.is_reachable = false, .choice = {.is_auto_on = true}}));
  wait_unreachable();
  tap("Routine B");
  tap("Log set 1", 100);
  expect(count_calls() == 0, "a call was sent to an unreachable Home Assistant");
  expect_text("Can't reach Home Assistant");  // not tried again: TriggerService's host test (once per session id)
}

// A running session of Routine B (the demo's second in the rotation) and its first set, as the web app logs them and
// a pull brings them: another writer's records, a minute old.
std::vector<journal::Record> make_pulled_session() {
  const history::TrainingState& state = get_sim_training()->get_state();
  const routines::Routine* routine = state.find_routine(state.rotation.routine_ids.at(1));
  if (routine == nullptr) return {};
  const auto items = routines::get_session_items(*routine, 0);
  if (items.empty()) return {};
  const int64_t at_ms = local_time::from_stockholm({2026, 12, 24}, 9 * 60 + 41, 0, 0) * 1000;  // the sim's start
  const journal::WriterId web = *journal::RecordId::parse_hex("0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e0e");
  session::Session session{.id = *journal::RecordId::parse_hex("0e0e0e0e0e0e0e0e0e0e0e0e00000001"),
                           .routine_id = routine->id,
                           .variant_index = 0,
                           .started_at_ms = at_ms,
                           .day = local_time::to_stockholm(at_ms / 1000).date};
  session::LoggedSet set{.id = *journal::RecordId::parse_hex("0e0e0e0e0e0e0e0e0e0e0e0e00000002"),
                         .session_id = session.id,
                         .exercise_id = items.front().entry.exercise_id,
                         .set_number = 1,
                         .weight_g = 20'000,
                         .reps = items.front().entry.reps,
                         .logged_at_ms = at_ms};
  journal::Record session_record;
  session_record.id = session.id;
  session_record.kind = journal::RecordKind::session;
  session_record.changed_at_ms = at_ms;
  session_record.writer = web;
  session_record.data = session::encode_session_data(session);
  journal::Record set_record;
  set_record.id = set.id;
  set_record.kind = journal::RecordKind::set;
  set_record.changed_at_ms = at_ms;
  set_record.writer = web;
  set_record.data = session::encode_set_data(set);
  return {session_record, set_record};
}

// Auto workout music runs for a session the board starts, never for one the web started (a pulled running session).
void open_auto_workout_music_pulled() {
  start_sim_app(make_start({.choice = {.is_auto_on = true}}));
  std::vector<journal::Record> pulled = make_pulled_session();
  expect(pulled.size() == 2, "no pulled session made");
  int32_t stored = 0;
  get_sim_training()->store_pulled(std::move(pulled),
                                   [&stored](shared::Result<int32_t> result) { stored = result.value_or(-1); });
  settle(500);
  expect(stored == 2, "the pull stored " + std::to_string(stored) + " records, not 2");
  const size_t sets_before = get_sim_training()->get_state().sets.size();
  tap("Routine B");  // HOME's split bar: IN PROGRESS
  tap("Log set 2", 100);
  const history::TrainingState& state = get_sim_training()->get_state();
  expect(state.sets.size() == sets_before + 1, "LOG logged no set");
  if (!state.sets.empty()) {
    expect(state.sets.back().session_id == *journal::RecordId::parse_hex("0e0e0e0e0e0e0e0e0e0e0e0e00000001"),
           "the set did not join the pulled session");
  }
  advance_sim_app(1'000);
  settle();
  expect(count_calls() == 0, std::to_string(count_calls()) + " calls for a pulled session, not 0");
  expect_no_text("Sending…");
}

}  // namespace

void add_sim_scenarios_triggers(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "settings.home_assistant", open_settings_section);
  add_sim_scenario(scenarios, "settings.home_assistant.none", open_settings_section_none);
  add_sim_scenario(scenarios, "trigger.notify_picker", open_notify_list);
  add_sim_scenario(scenarios, "trigger.notify_picker.picked", open_notify_picked);
  add_sim_scenario(scenarios, "trigger.notify_picker.logged_out", open_notify_logged_out);
  add_sim_scenario(scenarios, "trigger.music_player_picker", open_music_player_picker);
  add_sim_scenario(scenarios, "trigger.volume_level_picker", open_volume_level_picker);
  add_sim_scenario(scenarios, "trigger.playback_control_picker", open_playback_control_picker);
  add_sim_scenario(scenarios, "trigger.volume_control_picker", open_volume_control_picker);
  add_sim_scenario(scenarios, "trigger.list", open_list);
  add_sim_scenario(scenarios, "trigger.list.auto_on", open_list_auto_on);
  add_sim_scenario(scenarios, "trigger.list.three", open_list_three);
  add_sim_scenario(scenarios, "trigger.list.none_marked", open_list_none_marked);
  add_sim_scenario(scenarios, "trigger.list.empty", open_list_empty);
  add_sim_scenario(scenarios, "trigger.list.logged_out", open_list_logged_out);
  add_sim_scenario(scenarios, "trigger.edit.new", open_new);
  add_sim_scenario(scenarios, "trigger.edit.runs_picker", open_runs_picker);
  add_sim_scenario(scenarios, "trigger.edit.picked", open_picked);
  add_sim_scenario(scenarios, "trigger.edit.saved", open_saved);
  add_sim_scenario(scenarios, "trigger.edit.filled", open_filled);
  add_sim_scenario(scenarios, "trigger.edit.label", open_label);
  add_sim_scenario(scenarios, "trigger.edit.workout", open_workout);
  add_sim_scenario(scenarios, "trigger.edit.discard", open_discard);
  add_sim_scenario(scenarios, "trigger.edit.confirm", open_confirm);
  add_sim_scenario(scenarios, "trigger.edit.confirm_workout", open_confirm_workout);
  add_sim_scenario(scenarios, "trigger.edit.deleted", open_deleted);
  add_sim_scenario(scenarios, "trigger.edit.save_failed", open_save_failed);
  add_sim_scenario(scenarios, "music.triggers", open_music_triggers);
  add_sim_scenario(scenarios, "music.triggers.sending", open_music_sending);
  add_sim_scenario(scenarios, "music.triggers.done", open_music_done);
  add_sim_scenario(scenarios, "music.triggers.failed", open_music_failed);
  add_sim_scenario(scenarios, "music.triggers.three", open_music_three);
  add_sim_scenario(scenarios, "music.triggers.unreachable", open_music_unreachable);
  add_sim_scenario(scenarios, "music.triggers.logged_out", open_music_logged_out);
  add_sim_scenario(scenarios, "music.ha_player", open_music_ha_player);
  add_sim_scenario(scenarios, "music.no_previous", open_no_previous);
  add_sim_scenario(scenarios, "music.fixed_volume", open_fixed_volume);
  add_sim_scenario(scenarios, "session.media.workout_music", open_bar);
  add_sim_scenario(scenarios, "session.media.workout_music_sending", open_bar_sending);
  add_sim_scenario(scenarios, "session.media.workout_music_done", open_bar_done);
  add_sim_scenario(scenarios, "session.media.workout_music_failed", open_bar_failed);
  add_sim_scenario(scenarios, "session.media.workout_music_unreachable", open_bar_unreachable);
  add_sim_scenario(scenarios, "session.media.workout_music_none", open_bar_none);
  add_sim_scenario(scenarios, "session.media.auto_workout_music", open_auto_workout_music);
  add_sim_scenario(scenarios, "session.media.auto_workout_music_unreachable", open_auto_workout_music_unreachable);
  add_sim_scenario(scenarios, "session.media.auto_workout_music_pulled", open_auto_workout_music_pulled);
}

}  // namespace sim
