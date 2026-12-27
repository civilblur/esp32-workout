// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/entity_filter.h at a4cb6b61; changed: nothing
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/entity_options.h"

namespace home_assistant {

// A media player picker's segments `ALL` / `ACTIVE` / `AVAILABLE` (owner): by the entity's state.
enum class PlayerStateFilter : uint8_t {
  all,        // every media player
  active,     // playing: state `playing`
  available,  // any state but `unavailable` (`unknown`, `off`, `idle`, `paused`, … too: the owner's "any value that
              // isn't unavailable"); a stored row without its state yet too
};

// What a picker's search field and segments narrow its options to.
struct EntityFilter {
  std::string search_text;  // found anywhere in the name or entity id, case ignored (ASCII letters), outer spaces
                            // ignored; empty = any
  std::string domain;       // e.g. "script"; empty = every domain
  PlayerStateFilter player_state = PlayerStateFilter::all;
};

// Home Assistant's domain of an entity id: the part before the first dot ("script" for "script.shuffle"); empty
// without a dot.
std::string_view get_entity_domain(std::string_view entity_id);

bool is_option_matching(const EntityOption& option, const EntityFilter& filter);

// Whether a picker's lead row (NONE, VOLUME, …) shows under the filter: its label holds the search text (case
// ignored, as for an option; empty = any) and no segment is chosen (a lead row is in no domain and has no state).
bool is_lead_matching(std::string_view label, const EntityFilter& filter);

// The options that match the filter, in their order.
std::vector<EntityOption> make_filtered_options(std::span<const EntityOption> options, const EntityFilter& filter);

// The domains, in the given order, that at least one option is in.
std::vector<std::string_view> make_option_domains(std::span<const EntityOption> options,
                                                  std::span<const std::string_view> domains);

}  // namespace home_assistant
