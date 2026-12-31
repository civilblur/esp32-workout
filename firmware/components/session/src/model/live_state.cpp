#include "session/model/live_state.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <tuple>

#include "session/model/rest_timer.h"
#include "session/model/session_rules.h"

namespace session {
namespace {

int64_t add_saturating(int64_t a, int64_t b) {
  int64_t sum = 0;
  if (__builtin_add_overflow(a, b, &sum)) return b > 0 ? std::numeric_limits<int64_t>::max()
                                                       : std::numeric_limits<int64_t>::min();
  return sum;
}

const Session* find_by_id(std::span<const Session> sessions, const journal::RecordId& id) {
  const auto found = std::ranges::find(sessions, id, &Session::id);
  return found != sessions.end() ? &*found : nullptr;
}

const exercises::Exercise* find_exercise(std::span<const exercises::Exercise> exercises, const journal::RecordId& id) {
  const auto found = std::ranges::find(exercises, id, &exercises::Exercise::id);
  return found != exercises.end() ? &*found : nullptr;
}

const routines::Routine* find_routine(std::span<const routines::Routine> routines, const journal::RecordId& id) {
  const auto found = std::ranges::find(routines, id, &routines::Routine::id);
  return found != routines.end() ? &*found : nullptr;
}

// GLOSSARY "Counted", with the server's extra: the set's exercise has a record. A hidden session's count is asked once.
class Counted {
 public:
  explicit Counted(const DecideInput& input) : input_(input) {}
  bool is_counted(const LoggedSet& set) {
    if (set.is_hidden || find_exercise(input_.exercises, set.exercise_id) == nullptr) return false;
    const auto known = sessions_.find(set.session_id);
    if (known != sessions_.end()) return known->second;
    const Session* session = find_by_id(input_.sessions, set.session_id);
    const bool counts = session != nullptr && is_session_counted(*session, input_.sets);
    sessions_.emplace(set.session_id, counts);
    return counts;
  }

 private:
  const DecideInput& input_;
  std::map<journal::RecordId, bool> sessions_;
};

// L3's rest: the session's item, else any variant's entry, else the exercise's own; 0 when none is known.
int32_t find_rest_s(std::span<const routines::SessionItem> items, const routines::Routine* routine,
                    const exercises::Exercise* exercise, const journal::RecordId& exercise_id) {
  for (const routines::SessionItem& item : items) {
    if (item.entry.exercise_id == exercise_id) return item.entry.rest_s;
  }
  if (routine != nullptr) {
    for (const auto& variant : routine->variants) {
      for (const routines::RoutineEntry& entry : variant) {
        if (entry.exercise_id == exercise_id) return entry.rest_s;
      }
    }
  }
  return exercise != nullptr ? exercise->rest_s : 0;
}

}  // namespace

LiveState decide_live_state(const DecideInput& input, int64_t now_ms) {
  LiveState state;
  const int64_t latest = add_saturating(now_ms, kFutureSlackMs);
  const int64_t gap_ms = input.gap_ms;
  Counted counted{input};
  const std::span<const LoggedSet> sets = input.sets;

  // L1, L2: the newest candidate set that counts.
  size_t last_index = sets.size();
  for (size_t i = sets.size(); i-- > 0;) {
    if (sets[i].logged_at_ms > latest || !counted.is_counted(sets[i])) continue;
    last_index = i;
    break;
  }
  if (last_index == sets.size()) return state;
  const LoggedSet& last = sets[last_index];
  if (now_ms >= add_saturating(last.logged_at_ms, gap_ms)) return state;  // L7
  const Session* running = find_by_id(input.sessions, last.session_id);
  if (running == nullptr) return state;

  // L1: the twins, from the sessions with a candidate set inside the running span's reach. Going back from the last
  // set, a session's first counted set is its newest: its span's end.
  const int64_t run_start = running->started_at_ms;
  const int64_t run_end = add_saturating(last.logged_at_ms, gap_ms);
  // The scan stops a gap before the running session's first set too (a start far in the past must not walk the whole
  // history); every side stops at the same place.
  int64_t run_first = last.logged_at_ms;
  for (size_t i = 0; i <= last_index; ++i) {
    if (sets[i].session_id != running->id || sets[i].logged_at_ms > latest || !counted.is_counted(sets[i])) continue;
    run_first = sets[i].logged_at_ms;
    break;
  }
  const int64_t floor = std::max(run_start, run_first - gap_ms);
  std::vector<const Session*> group{running};
  std::vector<journal::RecordId> seen{running->id};
  for (size_t i = last_index + 1; i-- > 0;) {
    const LoggedSet& set = sets[i];
    if (add_saturating(set.logged_at_ms, gap_ms) < floor) break;
    if (!counted.is_counted(set) || std::ranges::find(seen, set.session_id) != seen.end()) continue;
    seen.push_back(set.session_id);
    const Session* other = find_by_id(input.sessions, set.session_id);
    if (other == nullptr || other->routine_id != running->routine_id) continue;
    const int64_t end = add_saturating(set.logged_at_ms, gap_ms);
    if (other->started_at_ms <= run_end && run_start <= end) group.push_back(other);
  }
  std::ranges::sort(group, [](const Session* a, const Session* b) {
    return std::tie(a->started_at_ms, a->id) < std::tie(b->started_at_ms, b->id);
  });
  const Session& canonical = *group.front();

  // Sets done by exercise, over the group's counted candidate sets.
  std::map<journal::RecordId, int32_t> done;
  for (const LoggedSet& set : sets) {
    if (set.logged_at_ms > latest) continue;
    if (std::ranges::find(group, set.session_id, &Session::id) == group.end() || !counted.is_counted(set)) continue;
    ++done[set.exercise_id];
  }
  const auto done_of = [&done](const journal::RecordId& id) {
    const auto found = done.find(id);
    return found != done.end() ? found->second : 0;
  };

  const routines::Routine* routine =
      canonical.routine_id ? find_routine(input.routines, *canonical.routine_id) : nullptr;
  // As the server reads a session for the decision: a variant only 1-9 (index 0-8), else none.
  const int32_t variant_index = canonical.variant_index < kMaxVariants ? canonical.variant_index : -1;
  std::vector<routines::SessionItem> items;
  if (routine != nullptr) items = routines::get_session_items(*routine, variant_index);

  LiveState::Session& out = state.session.emplace();
  out.id = canonical.id;
  for (auto it = group.begin() + 1; it != group.end(); ++it) out.twins.push_back((*it)->id);
  if (out.twins.size() > kMaxTwins) out.twins.erase(out.twins.begin(), out.twins.end() - kMaxTwins);
  out.routine_id = canonical.routine_id;
  out.variant_index = variant_index;
  out.started_at_ms = canonical.started_at_ms;
  out.ends_at_ms = run_end;
  out.last_set_id = last.id;
  out.last_exercise_id = last.exercise_id;
  out.last_logged_at_ms = last.logged_at_ms;

  // L3: the rest; legacy from the last set's own session (the running one).
  const int32_t rest_s = find_rest_s(items, routine, find_exercise(input.exercises, last.exercise_id), last.exercise_id);
  const std::span<const RestChange> changes =
      input.find_rest_changes ? input.find_rest_changes(last.id) : std::span<const RestChange>{};
  const int64_t end = get_rest_end_ms(running->rest, changes, last, rest_s);
  if (end > last.logged_at_ms) {
    out.rest_set_id = last.id;
    out.rest_ends_at_ms = end;
    out.rest_total_ms = end - last.logged_at_ms;
  }

  // L5: what comes next.
  if (routine != nullptr) {
    std::vector<NextRow> rows;
    for (const routines::SessionItem& item : items) {
      const exercises::Exercise* exercise = find_exercise(input.exercises, item.entry.exercise_id);
      rows.push_back({.exercise_id = item.entry.exercise_id,
                      .done = done_of(item.entry.exercise_id),
                      .sets = item.entry.sets,
                      .is_hidden = exercise == nullptr || exercise->is_hidden});
    }
    out.next_exercise_id = find_next_exercise(rows, last.exercise_id);
  } else {
    out.next_exercise_id = last.exercise_id;
  }
  if (out.next_exercise_id) out.next_set_no = done_of(*out.next_exercise_id) + 1;
  return state;
}

}  // namespace session
