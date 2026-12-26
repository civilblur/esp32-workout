// The Presence sensor page's view and SCREEN's Presence sensor row: see display/ui/presence_views.h.
#include <array>
#include <string_view>

#include "copy/copy.h"
#include "display/model/display_brightness.h"
#include "display/model/presence.h"
#include "display/ui/presence_views.h"
#include "home_assistant/model/entity_domains.h"
#include "home_assistant/ui/entity_picker_view.h"

namespace display::ui {
namespace {

using copy::CopyId;
using home_assistant::HaStatus;

std::string get_text(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_text(CopyId id, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

// What the sensor does: it wakes the screen, not in the sleep hours unless STAY ON WHILE SOMEONE IS THERE is on.
std::vector<ScreenNote> make_wake_notes(const DisplaySchedule& schedule) {
  std::vector<ScreenNote> notes{{get_text(CopyId::presence_wakes), false}};
  if (has_sleep_hours(schedule) && !schedule.is_on_while_occupied) {
    notes.push_back({format_text(CopyId::presence_not_in_sleep_hours, make_sleep_row_text(schedule)), false});
  }
  return notes;
}

// The screen timeout a vacant room runs (Screen off after, 30 s with Never), as SCREEN's stepper says it.
std::string make_vacant_timeout_text(const ScreenService& screen) {
  const int32_t timeout_s = to_applied_timeout_s(Presence::vacant, screen.get_timeout_s(), false);
  return make_timeout_text(timeout_s);
}

}  // namespace

std::string make_presence_sensor_row_text(const HaChoices& choices) {
  return choices.presence ? std::string(choices.presence->name) : get_text(CopyId::off);
}

home_assistant::PickerSpec make_presence_sensor_picker_spec() {
  return {.title = get_text(CopyId::ha_presence_sensor),
          .domains = home_assistant::kPresenceDomains,
          .has_player_state_filter = false,
          .pinned_label = get_text(CopyId::picker_none),
          .keep = is_presence_sensor,
          .shows_states = true,
          .to_state_text = make_presence_state_text};
}

std::string make_presence_state_text(std::string_view state) {
  const Presence presence = to_presence(state);
  if (presence == Presence::occupied) return get_text(CopyId::presence_someone_there);
  if (presence == Presence::vacant) return get_text(CopyId::presence_no_one_there);
  return std::string(home_assistant::to_entity_state_text(state));
}

PresenceSensorView make_presence_sensor_view(const ScreenService& screen, const HaChoices& choices) {
  PresenceSensorView view{
      .title = get_text(CopyId::ha_presence_sensor),
      .back = get_text(CopyId::back),
      .sensor_label = get_text(CopyId::ha_presence_sensor),
      .sensor_name = choices.presence ? std::string(choices.presence->name) : get_text(CopyId::picker_none)};
  // Home Assistant's status as it is now (the service reads it on its tick, up to 1 s later).
  const HaStatus status = screen.get_ha_status();
  if (status == HaStatus::logged_out) {
    view.notes = {{get_text(CopyId::picker_log_in_first), true}};
    if (choices.presence) view.notes.push_back({get_text(CopyId::presence_until_then), false});
    return view;
  }
  if (!choices.presence) {
    view.notes = {{get_text(CopyId::presence_pick_sensor), false}};
    return view;
  }
  const Presence presence = status == HaStatus::connected ? screen.get_presence() : Presence::unknown;
  if (presence == Presence::unknown) {
    // As logged out: only why (in warn when something failed) and that the screen works as without a sensor; the wake
    // and sleep lines don't apply now.
    view.state_text = get_text(CopyId::ha_state_unknown);
    view.is_state_dim = true;
    if (status == HaStatus::unreachable) {
      view.notes = {{get_text(CopyId::ha_cant_reach), true}, {get_text(CopyId::presence_until_then), false}};
    } else if (status == HaStatus::connecting) {
      view.notes = {{get_text(CopyId::ha_connecting), false}, {get_text(CopyId::presence_until_then), false}};
    } else if (screen.is_presence_unavailable()) {
      view.notes = {{get_text(CopyId::presence_sensor_unavailable), true},
                    {get_text(CopyId::presence_until_back), false}};
    } else {  // connected, the sensor's first state not in yet
      view.notes = {{get_text(CopyId::picker_loading), false}, {get_text(CopyId::presence_until_then), false}};
    }
    return view;
  }
  view.notes = make_wake_notes(screen.get_schedule());
  view.state_text =
      get_text(presence == Presence::occupied ? CopyId::presence_someone_there : CopyId::presence_no_one_there);
  view.notes.push_back({format_text(CopyId::presence_turns_off_after, make_vacant_timeout_text(screen)), false});
  return view;
}

}  // namespace display::ui
