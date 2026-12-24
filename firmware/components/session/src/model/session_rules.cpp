#include "session/model/session_rules.h"

#include <algorithm>
#include <tuple>

#include "local_time/model/stockholm_time.h"

namespace session {
namespace {

const Session* find_session(std::span<const Session> sessions, const journal::RecordId& id) {
  const auto found = std::ranges::find(sessions, id, &Session::id);
  return found == sessions.end() ? nullptr : &*found;
}

// The order sets were logged in.
bool is_logged_after(const LoggedSet& set, const LoggedSet* other) {
  return other == nullptr ||
         std::tie(set.logged_at_ms, set.seq) >= std::tie(other->logged_at_ms, other->seq);
}

}  // namespace

bool is_session_counted(const Session& session, std::span<const LoggedSet> sets) {
  if (!session.is_hidden) return true;
  return std::ranges::any_of(sets, [&](const LoggedSet& set) {
    return set.session_id == session.id && !set.is_hidden && set.changed_at_ms > session.changed_at_ms;
  });
}

bool is_set_counted(const LoggedSet& set, std::span<const Session> sessions, std::span<const LoggedSet> sets) {
  if (set.is_hidden) return false;
  const Session* session = find_session(sessions, set.session_id);
  return session != nullptr && is_session_counted(*session, sets);
}

std::optional<journal::RecordId> find_running_session(std::span<const Session> sessions,
                                                      std::span<const LoggedSet> sets, int64_t now_ms,
                                                      int64_t gap_ms) {
  const LoggedSet* newest = nullptr;
  for (const LoggedSet& set : sets) {
    // The order test first: the counting one searches the spans.
    if (is_logged_after(set, newest) && is_set_counted(set, sessions, sets)) newest = &set;
  }
  if (newest == nullptr || now_ms - newest->logged_at_ms >= gap_ms) return std::nullopt;
  return newest->session_id;
}

LogSetPlan plan_log_set(std::span<const Session> sessions, std::span<const LoggedSet> sets,
                        const LogSetRequest& request, journal::RecordTime now, int64_t gap_ms,
                        const std::function<journal::RecordId()>& make_id) {
  LogSetPlan plan;
  const auto running = find_running_session(sessions, sets, now.unix_ms, gap_ms);
  const Session* joined = running ? find_session(sessions, *running) : nullptr;
  if (joined != nullptr && joined->routine_id != request.routine_id) joined = nullptr;
  if (joined == nullptr) {
    plan.new_session = Session{.id = make_id(),
                               .routine_id = request.routine_id,
                               .variant_index = request.variant_index,
                               .started_at_ms = now.unix_ms,
                               .day = local_time::to_stockholm(now.unix_ms / 1000).date,
                               .is_approximate = now.is_approximate};
  }
  const journal::RecordId session_id = joined != nullptr ? joined->id : plan.new_session->id;
  plan.set = {.id = make_id(),
              .session_id = session_id,
              .exercise_id = request.exercise_id,
              .set_number = count_sets_done(sets, session_id, request.exercise_id) + 1,
              .weight_g = request.weight_g,
              .reps = request.reps,
              .logged_at_ms = now.unix_ms,
              .is_approximate = now.is_approximate};
  return plan;
}

int32_t count_sets_done(std::span<const LoggedSet> sets, const journal::RecordId& session_id,
                        const journal::RecordId& exercise_id) {
  return static_cast<int32_t>(std::ranges::count_if(sets, [&](const LoggedSet& set) {
    return !set.is_hidden && set.session_id == session_id && set.exercise_id == exercise_id;
  }));
}

SetPrefill get_prefill(std::span<const Session> sessions, std::span<const LoggedSet> sets,
                       const exercises::Exercise& exercise, const routines::RoutineEntry* entry,
                       std::optional<journal::RecordId> current_session, int32_t set_number) {
  const auto is_of_exercise = [&](const LoggedSet& set) { return set.exercise_id == exercise.id; };

  const LoggedSet* newest_other = nullptr;    // the newest set of the exercise outside this session
  const LoggedSet* newest_current = nullptr;  // and in it
  for (const LoggedSet& set : sets) {
    if (!is_of_exercise(set)) continue;
    const LoggedSet*& newest = current_session == set.session_id ? newest_current : newest_other;
    if (is_logged_after(set, newest) && is_set_counted(set, sessions, sets)) newest = &set;
  }

  const LoggedSet* source = newest_current;
  if (newest_other != nullptr) {
    // Every visible set of a counted session counts.
    const LoggedSet* same_number = nullptr;
    for (const LoggedSet& set : sets) {
      if (is_of_exercise(set) && !set.is_hidden && set.session_id == newest_other->session_id &&
          set.set_number == set_number && is_logged_after(set, same_number)) {
        same_number = &set;
      }
    }
    source = same_number != nullptr ? same_number : newest_other;
  }
  if (source != nullptr) return {.weight_g = source->weight_g, .reps = source->reps};
  return {.weight_g = exercise.weight_g, .reps = entry != nullptr ? entry->reps : exercise.reps};
}

calendar::Date get_session_day(const Session& session) { return session.day; }

}  // namespace session
