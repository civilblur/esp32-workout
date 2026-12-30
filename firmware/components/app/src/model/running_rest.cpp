// The running session's rest: see app/model/running_rest.h.
#include "app/model/running_rest.h"

#include <algorithm>
#include <ranges>
#include <vector>

#include "session/model/rest_timer.h"
#include "session/model/session_rules.h"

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

std::optional<RunningRest> find_running_rest(const history::TrainingState& state, int64_t now_ms) {
  const int64_t gap_ms = state.settings.session_gap_min * kMinuteMs;
  const auto running = session::find_running_session(state.sessions, state.sets, now_ms, gap_ms);
  const session::Session* session = running ? state.find_session(*running) : nullptr;
  if (session == nullptr) return std::nullopt;
  const session::LoggedSet* last = nullptr;
  // The session screen's last set (SessionController::read): the newest counted one.
  for (const session::LoggedSet& set : std::views::reverse(state.sets)) {
    if (set.session_id == session->id && history::is_set_counted(state, set)) {
      last = &set;
      break;
    }
  }
  if (last == nullptr) return std::nullopt;
  const routines::Routine* routine = session->routine_id ? state.find_routine(*session->routine_id) : nullptr;
  const int32_t rest_s = get_rest_s(state, routine, session->variant_index, last->exercise_id);
  // The session screen's end: the record's rest while it names this set (+1 MIN here or on the web), else the rest.
  // L3: legacy is read from the last set's own session (the running one: the set is its newest).
  const int64_t ends_at_ms =
      session::get_rest_end_ms(session->rest, state.find_rest_changes(last->id), *last, rest_s);
  if (ends_at_ms <= last->logged_at_ms) return std::nullopt;
  RunningRest rest{.set_id = last->id, .ends_at_ms = ends_at_ms};

  // What comes next: the last set's exercise while it has planned sets left, else the next unfinished one.
  const auto name_of = [&state](const journal::RecordId& id) {
    const exercises::Exercise* exercise = state.find_exercise(id);
    return exercise != nullptr ? exercise->name : std::string();
  };
  const auto done_of = [&state, session](const journal::RecordId& id) {
    return session::count_sets_done(state.sets, session->id, id);
  };
  std::vector<routines::SessionItem> items;
  if (routine != nullptr) items = routines::get_session_items(*routine, session->variant_index);
  const auto is_open = [&state, &done_of](const routines::SessionItem& item) {
    const exercises::Exercise* exercise = state.find_exercise(item.entry.exercise_id);
    return exercise != nullptr && !exercise->is_hidden && done_of(item.entry.exercise_id) < item.entry.sets;
  };
  const auto same = std::ranges::find_if(items, [&](const routines::SessionItem& item) {
    return item.entry.exercise_id == last->exercise_id && is_open(item);
  });
  const auto next = same != items.end() ? same : std::ranges::find_if(items, is_open);
  rest.has_next = items.empty() || next != items.end();  // a session without a routine names the last exercise
  const journal::RecordId& next_id = next != items.end() ? next->entry.exercise_id : last->exercise_id;
  rest.exercise_name = name_of(next_id);
  rest.set_number = done_of(next_id) + 1;
  return rest;
}

}  // namespace app
