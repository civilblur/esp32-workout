// The Wake on presence page's view and SCREEN's Wake on presence row: see display/ui/presence_views.h.
#include <array>
#include <string_view>

#include "copy/copy.h"
#include "display/model/display_brightness.h"
#include "display/model/presence.h"
#include "display/ui/presence_views.h"
#include "home_assistant/model/entity_domains.h"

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

std::string make_wake_on_presence_row_text(const HaChoices& choices) {
  return choices.presence ? std::string(choices.presence->name) : get_text(CopyId::off);
}

home_assistant::PickerSpec make_presence_sensor_picker_spec() {
  return {.title = get_text(CopyId::ha_presence_sensor),
          .domains = home_assistant::kPresenceDomains,
          .has_player_state_filter = false,
          .pinned_label = get_text(CopyId::picker_none),
          .keep = is_presence_sensor,
          .shows_states = true};
}

WakeOnPresenceView make_wake_on_presence_view(const ScreenService& screen, const HaChoices& choices) {
  WakeOnPresenceView view{
      .title = get_text(CopyId::wake_on_presence),
      .back = get_text(CopyId::back),
      .sensor_label = get_text(CopyId::ha_presence_sensor),
      .sensor_name = choices.presence ? std::string(choices.presence->name) : get_text(CopyId::picker_none)};
  // Home Assistant's status as it is now (the service reads it on its tick, up to 1 s later).
  const HaStatus status = screen.get_ha_status();
  if (status == HaStatus::logged_out) {
    view.notes = {{get_text(CopyId::picker_log_in_first), true}};
    if (choices.presence) view.notes.push_back({get_text(CopyId::presence_until_log_in), false});
    return view;
  }
  if (!choices.presence) {
    view.notes = {{get_text(CopyId::presence_pick_sensor), false}};
    return view;
  }
  view.notes = make_wake_notes(screen.get_schedule());
  const Presence presence = status == HaStatus::connected ? screen.get_presence() : Presence::unknown;
  if (presence == Presence::unknown) {
    // The screen works as without a sensor; the warning says why when that is known (connecting, or no state yet:
    // nothing to say).
    view.state_text = get_text(CopyId::ha_state_unknown);
    view.is_state_dim = true;
    if (status == HaStatus::unreachable) {
      view.notes.push_back({get_text(CopyId::presence_cant_reach), true});
    } else if (status == HaStatus::connected && screen.is_presence_unavailable()) {
      view.notes.push_back({get_text(CopyId::presence_sensor_unavailable), true});
    }
    return view;
  }
  view.state_text =
      get_text(presence == Presence::occupied ? CopyId::presence_someone_there : CopyId::presence_no_one_there);
  view.notes.push_back({format_text(CopyId::presence_turns_off_after, make_vacant_timeout_text(screen)), false});
  return view;
}

}  // namespace display::ui
