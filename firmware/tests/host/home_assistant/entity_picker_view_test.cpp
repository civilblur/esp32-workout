// make_entity_picker_view (home_assistant/ui/entity_picker_view.h): what the entity picker layer shows for its spec
// and what it holds (EntityPicker.dc.html's states).
#include "home_assistant/ui/entity_picker_view.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "home_assistant/model/entity_domains.h"

using home_assistant::EntityOption;
using home_assistant::EntityPickerView;
using home_assistant::make_entity_picker_view;
using home_assistant::PickerEntry;
using home_assistant::PickerLoad;
using home_assistant::PickerSpec;
using shared::Error;

namespace {

EntityOption make_option(std::string_view entity_id, std::string_view name, std::string_view state = "") {
  EntityOption option;
  option.entity_id = entity_id;
  option.name = name;
  option.state = state;
  return option;
}

// The mockup's RUNS list, sorted by name as the source gives it.
std::vector<EntityOption> make_actions() {
  return {make_option("scene.evening_lights", "Evening lights", "2026-12-24T18:00:00"),
          make_option("automation.open_blinds", "Open blinds", "on"),
          make_option("input_button.ping", "Ping", "unknown"),
          make_option("button.restart_speaker", "Restart speaker", "unknown"),
          make_option("script.shuffle_playlist", "Shuffle playlist", "off"),
          make_option("script.workout_playlist", "Workout music", "off"),
          make_option("scene.workout", "Workout scene", "unknown")};
}

PickerSpec make_runs_spec() { return {.title = "Runs", .domains = home_assistant::kActionDomains}; }

PickerSpec make_presence_spec() {
  return {.title = "Presence sensor",
          .domains = home_assistant::kPresenceDomains,
          .pinned_label = "None",
          .shows_states = true};
}

PickerEntry make_loaded(std::vector<EntityOption> options) {
  return {.load = PickerLoad::loaded, .options = std::move(options)};
}

std::vector<std::string> get_names(const EntityPickerView& view) {
  std::vector<std::string> names;
  for (const home_assistant::PickerRow& row : view.rows) names.push_back(row.name);
  return names;
}

}  // namespace

TEST_CASE("entity_picker_view: the action picker has ALL and one segment per kind, BUTTON for both button domains") {
  const EntityPickerView view = make_entity_picker_view(make_runs_spec(), make_loaded(make_actions()));
  CHECK(view.title == "Runs");
  CHECK(view.has_search);
  CHECK(view.search_placeholder == "Search");
  CHECK(view.segments == std::vector<std::string>{"All", "Script", "Scene", "Automation", "Button"});
  CHECK(view.selected_segment == 0);
  CHECK(view.pinned_label.empty());
  CHECK(view.notice.empty());
  CHECK(view.action == EntityPickerView::Action::none);
  REQUIRE(view.rows.size() == 7);
  CHECK(view.rows[0].name == "Evening lights");
  CHECK(view.rows[0].entity_id == "scene.evening_lights");
  for (const home_assistant::PickerRow& row : view.rows) CHECK(row.state_text.empty());  // finding 6
}

TEST_CASE("entity_picker_view: a segment lists its kind; BUTTON lists button and input_button") {
  PickerEntry entry = make_loaded(make_actions());
  entry.segment = 2;  // SCENE
  EntityPickerView view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(view.selected_segment == 2);
  CHECK(get_names(view) == std::vector<std::string>{"Evening lights", "Workout scene"});
  entry.segment = 4;  // BUTTON
  view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(get_names(view) == std::vector<std::string>{"Ping", "Restart speaker"});
  REQUIRE(!view.rows.empty());
  CHECK(view.rows[0].option_index == 2);
}

TEST_CASE("entity_picker_view: segments only with more than one kind; the two button domains are one kind") {
  EntityPickerView view = make_entity_picker_view(
      make_runs_spec(), make_loaded({make_option("button.a", "A"), make_option("input_button.b", "B")}));
  CHECK(view.segments.empty());
  CHECK(view.rows.size() == 2);
  view = make_entity_picker_view(make_runs_spec(),
                                 make_loaded({make_option("script.a", "A"), make_option("scene.b", "B")}));
  CHECK(view.segments == std::vector<std::string>{"All", "Script", "Scene"});
}

TEST_CASE("entity_picker_view: while typing every kind is searched, no segments, name or id, case ignored") {
  PickerEntry entry = make_loaded(make_actions());
  entry.segment = 2;  // SCENE, chosen before typing
  entry.is_typing = true;
  entry.search_text = "WO";
  EntityPickerView view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(view.segments.empty());
  CHECK(get_names(view) == std::vector<std::string>{"Workout music", "Workout scene"});
  CHECK(view.search_text == "WO");
  CHECK(view.clear_text == "Clear");
  entry.search_text = "shuffle_";
  view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(get_names(view) == std::vector<std::string>{"Shuffle playlist"});
}

TEST_CASE("entity_picker_view: nothing found says so; an empty field has no CLEAR") {
  PickerEntry entry = make_loaded(make_actions());
  entry.is_typing = true;
  entry.search_text = "garage";
  EntityPickerView view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(view.rows.empty());
  CHECK(view.notice == "Nothing matches");
  CHECK(!view.is_notice_warn);
  CHECK(view.action == EntityPickerView::Action::none);
  entry.search_text.clear();
  view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(view.clear_text.empty());
  CHECK(view.notice.empty());
}

TEST_CASE("entity_picker_view: the presence picker pins None, shows states and no segments") {
  const std::vector<EntityOption> sensors{make_option("binary_sensor.hallway_motion", "Hallway motion", "off"),
                                          make_option("binary_sensor.living_room_presence", "Living room presence", "on"),
                                          make_option("binary_sensor.office", "Office occupancy", "unavailable")};
  PickerEntry entry = make_loaded(sensors);
  EntityPickerView view = make_entity_picker_view(make_presence_spec(), entry);
  CHECK(view.segments.empty());
  CHECK(view.pinned_label == "None");
  CHECK(view.pinned_detail.empty());  // one line
  CHECK(view.is_pinned_selected);  // nothing chosen yet
  home_assistant::PickerSpec same = make_presence_spec();
  same.pinned_detail = "Living room speaker";
  CHECK(make_entity_picker_view(same, entry).pinned_detail == "Living room speaker");
  REQUIRE(view.rows.size() == 3);
  CHECK(view.rows[0].state_text == "Off");
  CHECK(view.rows[1].state_text == "On");
  CHECK(view.rows[2].state_text == "Unavailable");

  entry.selected_id = "binary_sensor.living_room_presence";
  view = make_entity_picker_view(make_presence_spec(), entry);
  CHECK(!view.is_pinned_selected);
  CHECK(!view.rows[0].is_selected);
  CHECK(view.rows[1].is_selected);
}

TEST_CASE("entity_picker_view: a spec's own state words replace the picker's") {
  const std::vector<EntityOption> sensors{
      make_option("binary_sensor.hallway_motion", "Hallway motion", "off"),
      make_option("binary_sensor.living_room_presence", "Living room presence", "on")};
  PickerSpec spec = make_presence_spec();
  spec.to_state_text = [](std::string_view state) { return state == "on" ? std::string("Here") : std::string("Gone"); };
  const EntityPickerView view = make_entity_picker_view(spec, make_loaded(sensors));
  REQUIRE(view.rows.size() == 2);
  CHECK(view.rows[0].state_text == "Gone");
  CHECK(view.rows[1].state_text == "Here");
  spec.shows_states = false;  // no states: the words aren't asked for
  CHECK(make_entity_picker_view(spec, make_loaded(sensors)).rows[0].state_text.empty());
}

TEST_CASE("entity_picker_view: the pinned row stays whatever the search; a search that finds only it is no miss") {
  PickerEntry entry = make_loaded({make_option("binary_sensor.hallway_motion", "Hallway motion", "off")});
  entry.is_typing = true;
  entry.search_text = "garage";
  EntityPickerView view = make_entity_picker_view(make_presence_spec(), entry);
  CHECK(view.pinned_label == "None");
  CHECK(view.rows.empty());
  CHECK(view.notice == "Nothing matches");
  entry.search_text = "non";
  view = make_entity_picker_view(make_presence_spec(), entry);
  CHECK(view.rows.empty());
  CHECK(view.notice.empty());
}

TEST_CASE("entity_picker_view: loading shows Loading… under the search, the pinned row kept") {
  const EntityPickerView view = make_entity_picker_view(make_presence_spec(), PickerEntry{});
  CHECK(view.notice == "Loading…");
  CHECK(view.has_search);
  CHECK(view.segments.empty());
  CHECK(view.rows.empty());
  CHECK(view.pinned_label == "None");
  CHECK(view.action == EntityPickerView::Action::none);
}

TEST_CASE("entity_picker_view: a failed fetch says so in warn with TRY AGAIN") {
  CHECK(home_assistant::to_failed_load(Error::network_unreachable) == PickerLoad::failed);
  CHECK(home_assistant::to_failed_load(Error::protocol_invalid) == PickerLoad::failed);
  CHECK(home_assistant::to_failed_load(Error::auth_rejected) == PickerLoad::logged_out);
  const EntityPickerView view = make_entity_picker_view(make_runs_spec(), {.load = PickerLoad::failed});
  CHECK(view.notice == "Can't reach Home Assistant");
  CHECK(view.is_notice_warn);
  CHECK(view.action == EntityPickerView::Action::try_again);
  CHECK(view.action_text == "Try again");
  CHECK(view.segments.empty());
}

TEST_CASE("entity_picker_view: logged out asks to log in first, without a search field") {
  const EntityPickerView view = make_entity_picker_view(make_runs_spec(), {.load = PickerLoad::logged_out});
  CHECK(!view.has_search);
  CHECK(view.notice == "Log in to Home Assistant first");
  CHECK(!view.is_notice_warn);
  CHECK(view.action == EntityPickerView::Action::log_in);
  CHECK(view.action_text == "Log in");
}

TEST_CASE("entity_picker_view: Home Assistant listing none of the kind says so, nothing to search") {
  const EntityPickerView view = make_entity_picker_view(make_presence_spec(), make_loaded({}));
  CHECK(view.notice == "Nothing to choose from in Home Assistant");
  CHECK(!view.has_search);
  CHECK(view.pinned_label == "None");
}

TEST_CASE("entity_picker_view: a media player picker has ALL, ACTIVE and AVAILABLE by state") {
  const PickerSpec spec{.title = "Media player",
                        .domains = home_assistant::kMediaPlayerDomains,
                        .has_player_state_filter = true,
                        .shows_states = true};
  PickerEntry entry = make_loaded({make_option("media_player.den", "Den", "playing"),
                                   make_option("media_player.kitchen", "Kitchen", "unavailable"),
                                   make_option("media_player.office", "Office", "idle")});
  EntityPickerView view = make_entity_picker_view(spec, entry);
  CHECK(view.segments == std::vector<std::string>{"All", "Active", "Available"});
  CHECK(view.rows.size() == 3);
  CHECK(view.rows[0].state_text == "Playing");
  CHECK(view.rows[2].state_text == "Idle");
  entry.segment = 1;
  CHECK(get_names(make_entity_picker_view(spec, entry)) == std::vector<std::string>{"Den"});
  entry.segment = 2;
  CHECK(get_names(make_entity_picker_view(spec, entry)) == std::vector<std::string>{"Den", "Office"});
  entry.is_typing = true;
  view = make_entity_picker_view(spec, entry);
  CHECK(view.segments.empty());
  CHECK(view.rows.size() == 3);
}

TEST_CASE("entity_picker_view: a state without a copy word shows nothing") {
  CHECK(home_assistant::to_entity_state_text("on") == "On");
  CHECK(home_assistant::to_entity_state_text("off") == "Off");
  CHECK(home_assistant::to_entity_state_text("unknown") == "Unknown");
  CHECK(home_assistant::to_entity_state_text("2026-12-24T18:00:00").empty());
  CHECK(home_assistant::to_entity_state_text("").empty());
}

TEST_CASE("entity_picker_view: a list past the caps says so truthfully, with TRY AGAIN") {
  CHECK(home_assistant::to_failed_load(Error::too_large) == PickerLoad::too_large);
  const EntityPickerView view = make_entity_picker_view(make_runs_spec(), {.load = PickerLoad::too_large});
  CHECK(view.notice == "Too many to list");
  CHECK(view.is_notice_warn);
  CHECK(!view.has_search);  // nothing loaded to search
  CHECK(view.action == EntityPickerView::Action::try_again);
  CHECK(view.rows.empty());
}

TEST_CASE("entity_picker_view: at most 60 rows, then a line asks to search; search still finds the rest") {
  std::vector<EntityOption> scripts;
  for (int index = 0; index < 100; ++index) {
    const std::string number = (index < 10 ? "0" : "") + std::to_string(index);
    scripts.push_back(make_option("script.s" + number, "Script " + number));
  }
  PickerEntry entry = make_loaded(scripts);
  EntityPickerView view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(home_assistant::kPickerRowsMax == 60);
  CHECK(view.rows.size() == 60);
  CHECK(view.more_text == "Search to see more");
  CHECK(view.notice.empty());
  entry.search_text = "Script 99";
  view = make_entity_picker_view(make_runs_spec(), entry);
  REQUIRE(view.rows.size() == 1);
  CHECK(view.rows[0].option_index == 99);
  CHECK(view.more_text.empty());

  entry = make_loaded(std::vector<EntityOption>(scripts.begin(), scripts.begin() + 60));
  view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(view.rows.size() == 60);
  CHECK(view.more_text.empty());
}

TEST_CASE("entity_picker_view: the pinned row is not one of the 60") {
  std::vector<EntityOption> sensors;
  for (int index = 0; index < 61; ++index) {
    sensors.push_back(make_option("binary_sensor.s" + std::to_string(100 + index), "Sensor " + std::to_string(100 + index)));
  }
  const EntityPickerView view = make_entity_picker_view(make_presence_spec(), make_loaded(sensors));
  CHECK(view.pinned_label == "None");
  CHECK(view.rows.size() == 60);
  CHECK(view.more_text == "Search to see more");
}

TEST_CASE("entity_picker_view: the chosen entity past the 60 rows takes the last row") {
  std::vector<EntityOption> scripts;
  for (int index = 0; index < 100; ++index) {
    const std::string number = (index < 10 ? "0" : "") + std::to_string(index);
    scripts.push_back(make_option("script.s" + number, "Script " + number));
  }
  PickerEntry entry = make_loaded(scripts);
  entry.selected_id = "script.s80";
  EntityPickerView view = make_entity_picker_view(make_runs_spec(), entry);
  REQUIRE(view.rows.size() == 60);
  CHECK(view.rows[58].option_index == 58);
  CHECK(view.rows[59].option_index == 80);
  CHECK(view.rows[59].is_selected);
  CHECK(view.more_text == "Search to see more");
  entry.selected_id = "script.s30";  // inside the window: the rows as they are
  view = make_entity_picker_view(make_runs_spec(), entry);
  REQUIRE(view.rows.size() == 60);
  CHECK(view.rows[30].is_selected);
  CHECK(view.rows[59].option_index == 59);
  entry.selected_id = "script.s80";  // the search leaves it out: not added
  entry.search_text = "Script 1";
  view = make_entity_picker_view(make_runs_spec(), entry);
  CHECK(std::ranges::none_of(view.rows, &home_assistant::PickerRow::is_selected));
}

TEST_CASE("entity_picker_view: is_state_shown leaves a row's state out; the intro line is the spec's") {
  PickerSpec spec = make_runs_spec();
  spec.shows_states = true;
  spec.is_state_shown = [](std::string_view entity_id) { return entity_id.starts_with("automation."); };
  spec.intro = "What the choice is for.";
  const EntityPickerView view = make_entity_picker_view(spec, make_loaded(make_actions()));
  CHECK(view.intro == "What the choice is for.");
  REQUIRE(view.rows.size() == 7);
  CHECK(view.rows[0].state_text.empty());  // scene.evening_lights
  CHECK(view.rows[1].state_text == "On");  // automation.open_blinds
  CHECK(view.rows[5].state_text.empty());  // script.workout_playlist
  CHECK(make_entity_picker_view(make_runs_spec(), make_loaded(make_actions())).intro.empty());
}

// DESIGN-LANGUAGE "Several of a list" (the Alarm speakers, owner 2026-12-29): the ticked rows, the pinned row ticked
// while none is, and at the most the rows not ticked dim with the line that says why.
TEST_CASE("entity_picker_view: a picker of several ticks rows, and dims the rest at the most") {
  const PickerSpec spec{.title = "Alarm speakers",
                        .domains = home_assistant::kMediaPlayerDomains,
                        .pinned_label = "Same as media player",
                        .shows_states = true,
                        .is_multi = true,
                        .max_ticked = 2,
                        .full_line = "2 at most"};
  PickerEntry entry = make_loaded({make_option("media_player.den", "Den", "idle"),
                                   make_option("media_player.kitchen", "Kitchen", "playing"),
                                   make_option("media_player.office", "Office", "idle")});
  EntityPickerView view = make_entity_picker_view(spec, entry);
  CHECK(view.is_multi);
  CHECK(view.segments.empty());
  CHECK(view.is_pinned_selected);  // none ticked
  CHECK(std::ranges::none_of(view.rows, &home_assistant::PickerRow::is_selected));
  CHECK(view.full_line.empty());
  entry.ticked_ids = {"media_player.kitchen"};
  view = make_entity_picker_view(spec, entry);
  CHECK_FALSE(view.is_pinned_selected);
  CHECK(view.rows[1].is_selected);
  CHECK_FALSE(view.rows[0].is_dim);
  entry.ticked_ids = {"media_player.kitchen", "media_player.den"};
  view = make_entity_picker_view(spec, entry);
  CHECK(view.rows[0].is_selected);
  CHECK(view.rows[1].is_selected);
  CHECK_FALSE(view.rows[0].is_dim);
  CHECK(view.rows[2].is_dim);  // Office: no tick past the most
  CHECK(view.full_line == "2 at most");
}
