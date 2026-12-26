// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/entity_table.h at a4cb6b61; changed: is_resent (HaService's quiet window)
#pragma once

#include <functional>
#include <map>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "shared/model/error.h"
#include "shared/model/json.h"

namespace home_assistant {

// An entity's state string and attributes. String attributes as they are; numbers, booleans, lists and objects as
// their JSON text (0.5 → "0.5", false → "false"); null as "". std::pmr: kept per watched entity for as long as it is
// watched, so on the device its many small strings live in PSRAM (the default std::pmr resource, app_main), not the
// chip's scarce RAM (docs/research/ram-audit.md).
struct EntityState {
  std::pmr::string entity_id;
  std::pmr::string state;
  std::pmr::map<std::pmr::string, std::pmr::string, std::less<>> attributes;  // looked up by string_view
  // Sent again (GLOSSARY): the subscription a (re)connect sends brought it, within HaService's quiet window; not a
  // change from outside. Set only on the copy a watcher gets, never in the table.
  bool is_resent = false;
};

// The attribute's text, or "" when absent.
std::string_view get_entity_attribute(const EntityState& entity, std::string_view key);

// A state or attribute text as a number ("21.5", "0.45", "1024"); nullopt when empty, not wholly a number, or not
// finite.
std::optional<double> parse_entity_number(std::string_view text);

// Latest state of every watched entity, by entity id.
using EntityTable = std::pmr::map<std::pmr::string, EntityState, std::less<>>;

// Folds one `subscribe_entities` event (the message's parsed `event` member) into the table, in place: "a" adds or
// replaces entities, "c" changes them ("+" sets the state and attributes, "-" removes attributes), "r" removes
// entities. Returns the ids of the entities it added or whose state or attributes it really changed (not one whose
// values stayed the same, e.g. only a timestamp the table doesn't keep), each once, as views into `event` (valid while
// it lives); one the event also removes may be among them. protocol_invalid (table unchanged) when the event is not
// an object.
shared::Result<std::vector<std::string_view>> apply_entities_event(EntityTable& table, const cJSON& event);

}  // namespace home_assistant
