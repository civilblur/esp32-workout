// The running session's rest: see app/model/running_rest.h.
#include "app/model/running_rest.h"

#include <string>

namespace app {
namespace {

constexpr int64_t kMinuteMs = 60'000;

}  // namespace

int32_t get_rest_s(const history::TrainingState& state, const routines::Routine* routine, int32_t variant_index,
                   const journal::RecordId& exercise_id) {
  if (routine != nullptr) {
    for (const routines::SessionItem& item : routines::get_session_items(*routine, variant_index)) {
      if (item.entry.exercise_id == exercise_id) return item.entry.rest_s;
    }
    for (const auto& variant : routine->variants) {
      for (const routines::RoutineEntry& entry : variant) {
        if (entry.exercise_id == exercise_id) return entry.rest_s;
      }
    }
  }
  const exercises::Exercise* exercise = state.find_exercise(exercise_id);
  return exercise != nullptr ? exercise->rest_s : 0;
}

session::LiveState decide_live_state(const history::TrainingState& state, int64_t now_ms) {
  const session::DecideInput input{
      .sessions = state.sessions,
      .sets = state.sets,
      .exercises = state.exercises,
      .routines = state.routines,
      .find_rest_changes = [&state](const journal::RecordId& set_id) { return state.find_rest_changes(set_id); },
      .gap_ms = state.settings.session_gap_min * kMinuteMs};
  return session::decide_live_state(input, now_ms);
}

std::optional<RunningRest> find_running_rest(const history::TrainingState& state, int64_t now_ms) {
  return find_running_rest(state, decide_live_state(state, now_ms));
}

std::optional<RunningRest> find_running_rest(const history::TrainingState& state, const session::LiveState& live) {
  if (!live.session || !live.session->rest_set_id) return std::nullopt;
  const session::LiveState::Session& decided = *live.session;
  const exercises::Exercise* next = state.find_exercise(decided.next_exercise_id.value_or(decided.last_exercise_id));
  // No open row: a routine session with no planned set left names no set.
  return RunningRest{.set_id = *decided.rest_set_id,
                     .ends_at_ms = decided.rest_ends_at_ms,
                     .exercise_name = next != nullptr ? next->name : std::string(),
                     .set_number = decided.next_exercise_id ? decided.next_set_no : 1,
                     .has_next = decided.next_exercise_id.has_value()};
}

}  // namespace app
