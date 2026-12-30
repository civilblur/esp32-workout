#pragma once
// What an entity picker (GLOSSARY "Entity picker") lists, and where the list comes from. EntityPickerSource asks Home
// Assistant through HaConnection::fetch_resource (HaService adds the token and the outgoing gate): `/api/states` for
// entities, `/api/services` for the notify services (kNotifyDomain: not entities). The reply is parsed once, as it
// arrives, into the options (their strings on the default std::pmr resource, PSRAM on the device); the body is
// dropped as soon as it is parsed. The picker then searches and filters those options itself, never fetching again
// until TRY AGAIN.

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/entity_options.h"
#include "home_assistant/port/ha_connection.h"
#include "shared/model/error.h"

namespace home_assistant {

// The cap on `/api/states` (spec 6a "Requests"), and on `/api/services` (as large on a big install). A longer reply
// fails with too_large and nothing is kept.
inline constexpr size_t kStatesMaxBytes = 2 * 1024 * 1024;

// One picker: what it lists and how.
struct PickerSpec {
  // The layer's title: the label of the row that opened the picker (UX finding 14), a copy-table word.
  std::string title;
  // The domains listed, in segment order (static text: entity_domains.h). {kNotifyDomain} alone: the notify services.
  std::span<const std::string_view> domains;
  // ALL / ACTIVE / AVAILABLE in place of the domain segments (a media player picker).
  bool has_player_state_filter = false;
  // The pinned first row that chooses nothing (the copy row `picker_none`, "None": UX finding 15), where the choice
  // can be empty; none: every pick is an entity.
  std::optional<std::string> pinned_label;
  // The pinned row's second line (Same as media player: the player it stands for); empty: one line.
  std::string pinned_detail = {};
  // Narrows the options (the presence sensors: occupancy, presence and motion binary sensors); empty: all of them.
  std::function<bool(const EntityOption&)> keep;
  // Each row shows the entity's state (presence, light, media player). Never on action entities: there it says
  // nothing (UX finding 6).
  bool shows_states = false;
  // The words for an entity's state where shows_states (the presence sensor: Someone there / No one there); empty: the
  // picker's own (to_entity_state_text: On, Off, Playing, …).
  std::function<std::string(std::string_view state)> to_state_text;
  // Where shows_states: whether this entity's row shows its state (RUNS: scripts and automations, not scenes and
  // buttons); empty: every row.
  std::function<bool(std::string_view entity_id)> is_state_shown = {};
  // The rows' names made from the option (the notify actions have no friendly name: theirs come from the id); empty:
  // Home Assistant's. The options are sorted by them.
  std::function<std::string(const EntityOption&)> to_name = {};
  // A line under the header that says what the choice is for (NotifyPicker.dc.html); it stays while the rows scroll.
  // Empty: none.
  std::string intro = {};
  // Several can be ticked (the Alarm speakers, DESIGN-LANGUAGE "Several of a list"): a checkbox on each row, a tap
  // ticks or unticks it and the layer stays open; the pinned row unticks all. At most max_ticked (0: no limit): then
  // the rows not ticked are dim and take no tick, and full_line stands under the pinned row.
  bool is_multi = false;
  size_t max_ticked = 0;
  std::string full_line = {};
};

using EntityOptionsCallback = std::function<void(shared::Result<std::vector<EntityOption>>)>;

class EntityPickerSource {
 public:
  explicit EntityPickerSource(HaConnection& connection) : connection_(connection) {}

  // The spec's options, sorted by name (ASCII case ignored), `keep` and `to_name` applied. Errors as the connection
  // gives them (auth_rejected without a session: the picker asks to log in first; network_unreachable, remote_rejected,
  // too_large) or protocol_invalid for a reply that is not the list. Answers as the connection does: on the main loop,
  // at once without a session.
  void fetch(const PickerSpec& spec, EntityOptionsCallback on_done);

 private:
  HaConnection& connection_;
};

}  // namespace home_assistant
