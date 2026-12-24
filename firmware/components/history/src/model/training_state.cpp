#include "history/model/training_state.h"

#include <algorithm>

#include "session/model/session_rules.h"

namespace history {
namespace {

template <class T>
const T* find_by_id(const std::vector<T>& values, const journal::RecordId& id) {
  const auto found = std::ranges::find(values, id, &T::id);
  return found == values.end() ? nullptr : &*found;
}

}  // namespace

const exercises::Exercise* TrainingState::find_exercise(const journal::RecordId& id) const {
  return find_by_id(exercises, id);
}

const routines::Routine* TrainingState::find_routine(const journal::RecordId& id) const {
  return find_by_id(routines, id);
}

const session::Session* TrainingState::find_session(const journal::RecordId& id) const {
  return find_by_id(sessions, id);
}

bool is_set_counted(const TrainingState& state, const session::LoggedSet& set) {
  return session::is_set_counted(set, state.sessions, state.sets);
}

bool is_session_counted(const TrainingState& state, const session::Session& session) {
  return session::is_session_counted(session, state.sets);
}

}  // namespace history
