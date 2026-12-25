#include "suggestion/model/suggestion.h"

#include <algorithm>
#include <array>
#include <map>
#include <set>

#include "history/model/training_days.h"
#include "local_time/model/stockholm_time.h"
#include "routines/model/routine.h"
#include "session/model/session_rules.h"

namespace suggestion {

bool is_startable(const history::TrainingState& state, const routines::Routine& routine) {
  const auto is_shown = [&state](const routines::RoutineEntry& entry) {
    const exercises::Exercise* exercise = state.find_exercise(entry.exercise_id);
    return exercise != nullptr && !exercise->is_hidden;
  };
  return std::ranges::any_of(routine.entries, is_shown) ||
         std::ranges::any_of(routine.variants, [&](const auto& list) { return std::ranges::any_of(list, is_shown); });
}

namespace {

using exercises::MuscleGroup;
using routines::Routine;

constexpr int64_t kRestedMs = 2 * 86'400'000;  // GLOSSARY "Rested"
constexpr int32_t kCorePerWeek = 2;        // GLOSSARY "Core due"

struct DoneSession {
  const session::Session* session = nullptr;
  int64_t last_set_ms = 0;
};

// The newest counted set of a muscle group as a primary one.
struct GroupLast {
  int64_t set_ms = 0;
  int32_t day = 0;  // its session's day number
};

// What the counted sets say.
struct Past {
  calendar::Date today;
  std::map<journal::RecordId, DoneSession> sessions;  // counted ones with a counted set
  std::array<std::optional<GroupLast>, exercises::kMuscleGroupCount> group_last;
  bool is_core_due = false;

  // The routine's newest session; nullptr when it has none.
  const DoneSession* find_last_of(const journal::RecordId& routine_id) const {
    const DoneSession* last = nullptr;
    for (const auto& [id, done] : sessions) {
      if (done.session->routine_id != routine_id) continue;
      if (last == nullptr || done.last_set_ms > last->last_set_ms) last = &done;
    }
    return last;
  }
};

Past read_past(const history::TrainingState& state, int64_t now_ms) {
  std::map<journal::RecordId, const session::Session*> counted;
  for (const session::Session& session : state.sessions) {
    if (history::is_session_counted(state, session)) counted.emplace(session.id, &session);
  }

  Past past;
  past.today = local_time::to_stockholm(now_ms / 1000).date;
  const int32_t monday = history::get_week_start(past.today);
  std::set<journal::RecordId> core_sessions;  // this week's
  for (const session::LoggedSet& set : state.sets) {
    const auto found = counted.find(set.session_id);
    if (set.is_hidden || found == counted.end()) continue;
    DoneSession& done = past.sessions[set.session_id];
    done.session = found->second;
    done.last_set_ms = std::max(done.last_set_ms, set.logged_at_ms);

    const exercises::Exercise* exercise = state.find_exercise(set.exercise_id);
    if (exercise == nullptr) continue;
    const int32_t day = calendar::to_day_number(session::get_session_day(*done.session));
    auto& last = past.group_last[static_cast<size_t>(exercise->primary)];
    if (!last || set.logged_at_ms > last->set_ms) last = GroupLast{set.logged_at_ms, day};
    if (exercise->primary == MuscleGroup::core && day >= monday) {
      core_sessions.insert(set.session_id);
    }
  }
  past.is_core_due = static_cast<int32_t>(core_sessions.size()) < kCorePerWeek;
  return past;
}

// A routine with the variant it would be done with next.
struct Candidate {
  const Routine* routine = nullptr;
  const DoneSession* last = nullptr;
  int32_t variant_index = -1;
  std::vector<MuscleGroup> groups{};  // primary, each once, in list order

  bool has_core() const { return std::ranges::find(groups, MuscleGroup::core) != groups.end(); }
};

// Whether a session on that variant would have an exercise to show.
bool has_shown_item(const history::TrainingState& state, const Routine& routine, int32_t variant_index) {
  return std::ranges::any_of(routines::get_session_items(routine, variant_index), [&](const auto& item) {
    const exercises::Exercise* exercise = state.find_exercise(item.entry.exercise_id);
    return exercise != nullptr && !exercise->is_hidden;
  });
}

Candidate make_candidate(const history::TrainingState& state, const Past& past, const Routine& routine) {
  Candidate candidate{.routine = &routine, .last = past.find_last_of(routine.id)};
  const auto variant_count = static_cast<int32_t>(routine.variants.size());
  if (variant_count > 0) {
    const int32_t due =
        candidate.last == nullptr ? 0 : (candidate.last->session->variant_index + 1) % variant_count;
    candidate.variant_index = due;
    // A variant whose exercises were all deleted is passed over: START would open nothing.
    for (int32_t step = 0; step < variant_count; ++step) {
      const int32_t variant = (due + step) % variant_count;
      if (!has_shown_item(state, routine, variant)) continue;
      candidate.variant_index = variant;
      break;
    }
  }
  for (const routines::SessionItem& item : routines::get_session_items(routine, candidate.variant_index)) {
    const exercises::Exercise* exercise = state.find_exercise(item.entry.exercise_id);
    if (exercise == nullptr || exercise->is_hidden) continue;
    if (std::ranges::find(candidate.groups, exercise->primary) == candidate.groups.end()) {
      candidate.groups.push_back(exercise->primary);
    }
  }
  return candidate;
}

const Routine* find_visible(const history::TrainingState& state, const journal::RecordId& id) {
  const Routine* routine = state.find_routine(id);
  return routine != nullptr && !routine->is_hidden && is_startable(state, *routine) ? routine : nullptr;
}

// The visible routine after the one of the last session in the rotation; nullptr when the rotation has none.
const Routine* find_next_in_rotation(const history::TrainingState& state, const Past& past) {
  const auto& ids = state.rotation.routine_ids;
  size_t start = 0;
  int64_t last_ms = 0;
  bool is_found = false;
  for (const auto& [id, done] : past.sessions) {
    if (!done.session->routine_id || (is_found && done.last_set_ms <= last_ms)) continue;
    const auto at = std::ranges::find(ids, *done.session->routine_id);
    if (at == ids.end()) continue;
    start = static_cast<size_t>(at - ids.begin()) + 1;
    last_ms = done.last_set_ms;
    is_found = true;
  }
  for (size_t i = 0; i < ids.size(); ++i) {
    if (const Routine* routine = find_visible(state, ids[(start + i) % ids.size()])) return routine;
  }
  return nullptr;
}

bool is_rested(const Past& past, MuscleGroup group, int64_t now_ms) {
  const auto& last = past.group_last[static_cast<size_t>(group)];
  return !last || now_ms - last->set_ms >= kRestedMs;
}

int32_t count_rested(const Past& past, const Candidate& candidate, int64_t now_ms) {
  return static_cast<int32_t>(
      std::ranges::count_if(candidate.groups, [&](MuscleGroup group) { return is_rested(past, group, now_ms); }));
}

// Never done comes before any time.
bool is_done_longer_ago(const Candidate& a, const Candidate& b) {
  if (b.last == nullptr) return false;
  return a.last == nullptr || a.last->last_set_ms < b.last->last_set_ms;
}

// Reason::rested with the groups it names, or Reason::none when the routine has no rested group with a day count.
void set_rested_reason(const Past& past, const Candidate& pick, int64_t now_ms, Suggestion& suggestion) {
  const auto get_last = [&](MuscleGroup group) { return *past.group_last[static_cast<size_t>(group)]; };
  std::vector<MuscleGroup> groups;
  for (const MuscleGroup group : pick.groups) {
    if (past.group_last[static_cast<size_t>(group)] && is_rested(past, group, now_ms)) groups.push_back(group);
  }
  if (groups.empty()) {
    suggestion.reason = Reason::none;
    return;
  }
  std::ranges::stable_sort(groups, {}, [&](MuscleGroup group) { return get_last(group).set_ms; });
  if (groups.size() > 2) groups.resize(2);
  suggestion.reason = Reason::rested;
  suggestion.rested_days = history::count_days_since(get_last(groups.back()).day, past.today);
  suggestion.rested_groups = std::move(groups);
}

Suggestion suggest_most_rested(const history::TrainingState& state, const Past& past,
                               const std::vector<const Routine*>& visible, int64_t now_ms) {
  std::vector<Candidate> top;  // the routines with the most rested groups
  int32_t most = -1;
  for (const Routine* routine : visible) {
    Candidate candidate = make_candidate(state, past, *routine);
    const int32_t count = count_rested(past, candidate, now_ms);
    if (count < most) continue;
    if (count > most) top.clear();
    most = count;
    top.push_back(std::move(candidate));
  }

  // min_element keeps the first of equals: the list order.
  const auto longest_ago = std::ranges::min_element(top, is_done_longer_ago);
  auto pick = longest_ago;
  if (past.is_core_due && !pick->has_core()) {
    for (auto it = top.begin(); it != top.end(); ++it) {
      if (it->has_core() && (!pick->has_core() || is_done_longer_ago(*it, *pick))) pick = it;
    }
  }

  Suggestion suggestion{.routine_id = pick->routine->id, .variant_index = pick->variant_index};
  if (pick->last == nullptr) {
    suggestion.reason = Reason::not_done_yet;
  } else if (pick != longest_ago) {
    suggestion.reason = Reason::core_due;
  } else {
    set_rested_reason(past, *pick, now_ms, suggestion);
  }
  return suggestion;
}

}  // namespace

int32_t get_next_variant(const history::TrainingState& state, const routines::Routine& routine) {
  // Only the sessions are read, which no time changes.
  return make_candidate(state, read_past(state, 0), routine).variant_index;
}

std::optional<Suggestion> suggest_next(const history::TrainingState& state, int64_t now_ms) {
  std::vector<const Routine*> visible;
  for (const Routine& routine : state.routines) {
    if (!routine.is_hidden && is_startable(state, routine)) visible.push_back(&routine);
  }
  if (visible.empty()) return std::nullopt;

  const Past past = read_past(state, now_ms);
  const Routine* next = find_next_in_rotation(state, past);
  if (next == nullptr) return suggest_most_rested(state, past, visible, now_ms);

  const Candidate pick = make_candidate(state, past, *next);
  return Suggestion{
      .routine_id = next->id,
      .variant_index = pick.variant_index,
      .reason = past.is_core_due && !pick.has_core() ? Reason::next_in_rotation_add_core : Reason::next_in_rotation};
}

}  // namespace suggestion
