#include "session/model/session_rules.h"

#include <algorithm>
#include <ranges>

#include "local_time/model/stockholm_time.h"

namespace session {
namespace {

const Session* find_session(std::span<const Session> sessions, const journal::RecordId& id) {
  const auto found = std::ranges::find(sessions, id, &Session::id);
  return found == sessions.end() ? nullptr : &*found;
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
  // From the newest back: with a long history, only the first counted set is looked at.
  for (const LoggedSet& set : std::views::reverse(sets)) {
    if (!is_set_counted(set, sessions, sets)) continue;
    if (now_ms - set.logged_at_ms >= gap_ms) return std::nullopt;
    return set.session_id;
  }
  return std::nullopt;
}

LogSetPlan plan_log_set(std::span<const Session> sessions, std::span<const LoggedSet> sets,
                        const LogSetRequest& request, journal::RecordTime now, int64_t gap_ms,
                        const std::function<journal::RecordId()>& make_id) {
  LogSetPlan plan;
  std::optional<journal::RecordId> joined;
  if (request.is_join_decided) {
    // The shown state's session: it may be another device's canonical session not pulled here yet.
    joined = request.join_session_id;
  } else {
    const auto running = find_running_session(sessions, sets, now.unix_ms, gap_ms);
    const Session* found = running ? find_session(sessions, *running) : nullptr;
    if (found != nullptr && found->routine_id == request.routine_id) joined = found->id;
  }
  if (!joined) {
    plan.new_session = Session{.id = make_id(),
                               .routine_id = request.routine_id,
                               .variant_index = request.variant_index,
                               .started_at_ms = now.unix_ms,
                               .day = local_time::to_stockholm(now.unix_ms / 1000).date,
                               .is_approximate = now.is_approximate};
  }
  const journal::RecordId session_id = joined ? *joined : plan.new_session->id;
  plan.set = {.id = make_id(),
              .session_id = session_id,
              .exercise_id = request.exercise_id,
              .set_number = joined && request.set_number && *request.set_number >= 1
                                ? *request.set_number
                                : count_sets_done(sets, session_id, request.exercise_id) + 1,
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

std::vector<journal::RecordId> get_logged_exercise_ids(std::span<const LoggedSet> sets,
                                                       const journal::RecordId& session_id) {
  std::vector<journal::RecordId> ids;
  for (const LoggedSet& set : sets) {
    // Undone (hidden) sets too: an exercise whose only set was undone stays in the list, to be logged again.
    if (set.session_id != session_id || std::ranges::contains(ids, set.exercise_id)) continue;
    ids.push_back(set.exercise_id);
  }
  return ids;
}

SetPrefill get_prefill(std::span<const Session> sessions, std::span<const LoggedSet> sets,
                       const exercises::Exercise& exercise, const routines::RoutineEntry* entry,
                       std::optional<journal::RecordId> current_session, int32_t set_number) {
  const auto is_of_exercise = [&](const LoggedSet& set) { return set.exercise_id == exercise.id; };

  const LoggedSet* newest_other = nullptr;    // the newest set of the exercise outside this session
  const LoggedSet* newest_current = nullptr;  // and in it, when newer than that (else it is not asked for)
  for (const LoggedSet& set : std::views::reverse(sets)) {
    if (!is_of_exercise(set) || !is_set_counted(set, sessions, sets)) continue;
    if (current_session != set.session_id) {
      newest_other = &set;
      break;
    }
    if (newest_current == nullptr) newest_current = &set;
  }

  const LoggedSet* source = newest_current;
  if (newest_other != nullptr) {
    source = newest_other;
    // Every visible set of a counted session counts.
    for (const LoggedSet& set : std::views::reverse(sets)) {
      if (is_of_exercise(set) && !set.is_hidden && set.session_id == newest_other->session_id &&
          set.set_number == set_number) {
        source = &set;
        break;
      }
    }
  }
  if (source != nullptr) return {.weight_g = source->weight_g, .reps = source->reps};
  return {.weight_g = exercise.weight_g, .reps = entry != nullptr ? entry->reps : exercise.reps};
}

calendar::Date get_session_day(const Session& session) { return session.day; }

std::optional<journal::RecordId> find_next_exercise(std::span<const NextRow> rows,
                                                    const journal::RecordId& last_exercise_id) {
  const auto is_open = [](const NextRow& row) { return !row.is_hidden && row.done < row.sets; };
  const auto same = std::ranges::find_if(
      rows, [&](const NextRow& row) { return row.exercise_id == last_exercise_id && is_open(row); });
  if (same != rows.end()) return same->exercise_id;
  const auto first = std::ranges::find_if(rows, is_open);
  if (first != rows.end()) return first->exercise_id;
  return std::nullopt;
}

std::optional<journal::RecordId> find_session_to_join(const std::optional<LiveState::Session>& live,
                                                      const std::optional<journal::RecordId>& running_of_routine,
                                                      const std::optional<journal::RecordId>& routine_id) {
  if (live && live->routine_id == routine_id) return live->id;
  return running_of_routine;
}

}  // namespace session
