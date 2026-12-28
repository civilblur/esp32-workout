#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "shared/model/error.h"

namespace trigger {

// GLOSSARY "Trigger record": one trigger button. Its delete is the record's hidden flag.
struct TriggerButton {
  journal::RecordId id;
  std::string label;
  std::string entity_id;
  int32_t order = 0;
  bool is_workout_music = false;
  std::string other_keys = "{}";

  bool operator==(const TriggerButton&) const = default;
};

// protocol_invalid for another kind, without a label, or without an entity id. A hidden record parses too.
shared::Result<TriggerButton> parse_trigger(const journal::Record& record);
std::string encode_trigger(const TriggerButton& button);  // the record's `data`; empty when memory ran out

// The buttons shown: not hidden, by order, then label.
std::vector<TriggerButton> make_trigger_list(const history::TrainingState& state);
// The workout music button: of those marked so and not hidden, the one changed last.
std::optional<TriggerButton> find_workout_music(const history::TrainingState& state);

}  // namespace trigger
