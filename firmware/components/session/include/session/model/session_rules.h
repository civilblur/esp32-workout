#pragma once
// What counts, which session is running, what logging a set does, and what a new set starts at. `sets` is in the order
// the sets were logged (history::TrainingState::sets): the newest is looked for from the back.
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "calendar/date.h"
#include "exercises/model/exercise.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"
#include "routines/model/routine.h"
#include "session/model/live_state.h"
#include "session/model/session.h"

namespace session {

struct LogSetRequest {
  std::optional<journal::RecordId> routine_id;
  int32_t variant_index = -1;
  journal::RecordId exercise_id;
  int32_t weight_g = 0;
  int32_t reps = 0;
  // Set by a screen that follows the live state (L1's joining, find_session_to_join): join this session, or with none
  // start a new one. Unset: the running session's rule (plan_log_set).
  bool is_join_decided = false;
  std::optional<journal::RecordId> join_session_id;
  // The set number the screen shows (it counts the shown session's twins and the server's next set, also before the
  // pull). Unset: the joined session's sets of the exercise plus one (plan_log_set).
  std::optional<int32_t> set_number;
};

// GLOSSARY "Counted" (R22). Days, counts, rules and stats use these, never is_hidden alone.
// A session counts when it is not hidden, or when one of its visible sets changed after it was hidden.
bool is_session_counted(const Session& session, std::span<const LoggedSet> sets);
// A set counts when it is not hidden and its session exists and counts.
bool is_set_counted(const LoggedSet& set, std::span<const Session> sessions, std::span<const LoggedSet> sets);

// The session of the newest counted set, while that set is less than gap_ms before now_ms.
std::optional<journal::RecordId> find_running_session(std::span<const Session> sessions,
                                                      std::span<const LoggedSet> sets, int64_t now_ms, int64_t gap_ms);

// L5: a row of the session's routine (its items at the canonical session's variant).
struct NextRow {
  journal::RecordId exercise_id;
  int32_t done = 0;  // the group's counted sets of it
  int32_t sets = 0;  // planned
  bool is_hidden = false;  // or unknown
};
// The last set's exercise while its row is open, else the first open row (open: not hidden, fewer done than planned);
// none when no row is open.
std::optional<journal::RecordId> find_next_exercise(std::span<const NextRow> rows,
                                                    const journal::RecordId& last_exercise_id);

// L1's joining: the live session's id when its routine is `routine_id` (none matches none), else that routine's
// running session, else none (a new session).
std::optional<journal::RecordId> find_session_to_join(const std::optional<LiveState::Session>& live,
                                                      const std::optional<journal::RecordId>& running_of_routine,
                                                      const std::optional<journal::RecordId>& routine_id);

struct LogSetPlan {
  std::optional<Session> new_session;  // none: the set joins the running one
  LoggedSet set;
};

// The set joins the running session when that session's routine is the request's, else it starts one. make_id gives
// the new records their ids. changed_at_ms is left to whoever writes the records.
LogSetPlan plan_log_set(std::span<const Session> sessions, std::span<const LoggedSet> sets,
                        const LogSetRequest& request, journal::RecordTime now, int64_t gap_ms,
                        const std::function<journal::RecordId()>& make_id);

// The session's visible sets of the exercise.
int32_t count_sets_done(std::span<const LoggedSet> sets, const journal::RecordId& session_id,
                        const journal::RecordId& exercise_id);

// The exercises of the session's sets, undone ones too, in the order each was first logged: the session screen's list
// when the session's routine is gone or has nothing to show (an exercise whose only set was undone stays in it).
std::vector<journal::RecordId> get_logged_exercise_ids(std::span<const LoggedSet> sets,
                                                       const journal::RecordId& session_id);

struct SetPrefill {
  int32_t weight_g = 0;
  int32_t reps = 0;
};

// S4, S4a: set `set_number` of the newest other session with this exercise (its last set when it had fewer), else this
// session's previous set of it, else the exercise's weight and the entry's reps (the exercise's without an entry).
SetPrefill get_prefill(std::span<const Session> sessions, std::span<const LoggedSet> sets,
                       const exercises::Exercise& exercise, const routines::RoutineEntry* entry,
                       std::optional<journal::RecordId> current_session, int32_t set_number);

// The day the session counts for: the one it started on.
calendar::Date get_session_day(const Session& session);

}  // namespace session
