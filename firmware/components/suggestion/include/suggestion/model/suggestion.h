#pragma once
// GLOSSARY "Suggestion" (design "Suggestion").
#include <cstdint>
#include <optional>
#include <vector>

#include "exercises/model/muscle_group.h"
#include "history/model/training_state.h"
#include "journal/model/record.h"

namespace suggestion {

enum class Reason {
  next_in_rotation,
  next_in_rotation_add_core,  // core is due and the routine trains none
  rested,
  not_done_yet,  // the routine has no counted session
  core_due,      // picked over an equally rested routine for its core
};

struct Suggestion {
  journal::RecordId routine_id;
  int32_t variant_index = -1;  // -1: the routine has no variants
  Reason reason = Reason::next_in_rotation;
  // Reason::rested only: the two groups rested longest, the longest first, and the smaller of their whole days. A group
  // never trained is not named, so there may be one or none (then rested_days is 0).
  std::vector<exercises::MuscleGroup> rested_groups{};
  int32_t rested_days = 0;
};

// None when no routine is visible.
std::optional<Suggestion> suggest_next(const history::TrainingState& state, int64_t now_ms);

}  // namespace suggestion
