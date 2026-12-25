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
  none,          // nothing to say: no rested group with a day count (HOME shows no reason line)
};

struct Suggestion {
  journal::RecordId routine_id;
  int32_t variant_index = -1;  // -1: the routine has no variants
  Reason reason = Reason::next_in_rotation;
  // Reason::rested only: the one or two groups rested longest, the longest first, and the smaller of their calendar days
  // since the session that last trained them. A group never trained is not named.
  std::vector<exercises::MuscleGroup> rested_groups{};
  int32_t rested_days = 0;
};

// The variant the routine would be done with next: the one after its last session's; -1 without variants.
int32_t get_next_variant(const history::TrainingState& state, const routines::Routine& routine);

// Whether a session of it would have an exercise: the entries or a variant name a visible one.
bool is_startable(const history::TrainingState& state, const routines::Routine& routine);

// None when no routine is visible and startable.
std::optional<Suggestion> suggest_next(const history::TrainingState& state, int64_t now_ms);

}  // namespace suggestion
