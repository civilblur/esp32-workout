#include "history/model/training_state.h"

#include <algorithm>
#include <cstddef>

namespace history {
namespace {

template <class T>
const T* find_by_id(const std::vector<T>& values, const journal::RecordId& id) {
  const auto found = std::ranges::find(values, id, &T::id);
  return found == values.end() ? nullptr : &*found;
}

// R22: a set of a deleted session that changed after the delete brings the session back.
bool is_reviving(const TrainingState& state, const session::LoggedSet& set, const session::Session& session) {
  return set.session_id == session.id && !set.is_hidden && set.changed_at_ms > session.changed_at_ms &&
         state.find_exercise(set.exercise_id) != nullptr;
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

std::span<const session::RestChange> TrainingState::find_rest_changes(const journal::RecordId& set_id) const {
  const auto found = rest_changes.find(set_id);
  if (found == rest_changes.end()) return {};
  return found->second;
}

bool is_set_counted(const TrainingState& state, const session::LoggedSet& set) {
  if (set.is_hidden || state.find_exercise(set.exercise_id) == nullptr) return false;
  const session::Session* session = state.find_session(set.session_id);
  return session != nullptr && is_session_counted(state, *session);
}

bool is_session_counted(const TrainingState& state, const session::Session& session) {
  return !session.is_hidden || std::ranges::any_of(state.sets, [&](const session::LoggedSet& set) {
    return is_reviving(state, set, session);
  });
}

std::vector<const session::Session*> find_counted_sessions(const TrainingState& state) {
  std::vector<const session::Session*> sessions;
  for (const session::Session& session : state.sessions) sessions.push_back(&session);
  std::ranges::sort(sessions, {}, &session::Session::id);

  std::vector<bool> is_counted(sessions.size());
  for (size_t i = 0; i < sessions.size(); ++i) is_counted[i] = !sessions[i]->is_hidden;
  for (const session::LoggedSet& set : state.sets) {
    const auto found = std::ranges::lower_bound(sessions, set.session_id, {}, &session::Session::id);
    if (found == sessions.end()) continue;
    const auto i = static_cast<size_t>(found - sessions.begin());
    if (!is_counted[i] && is_reviving(state, set, **found)) is_counted[i] = true;
  }

  std::vector<const session::Session*> counted;
  for (size_t i = 0; i < sessions.size(); ++i) {
    if (is_counted[i]) counted.push_back(sessions[i]);
  }
  return counted;
}

}  // namespace history
