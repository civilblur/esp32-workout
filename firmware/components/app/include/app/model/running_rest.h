#pragma once
// The running session's rest (GLOSSARY "Rest timer"), worked out from the training state as the session screen counts
// it: from the session's last counted set, the rest of that set's exercise (the routine's entry, else the exercise's
// own), or the session record's `rest.ends_at_ms` while `rest.set_id` is that set (GLOSSARY "Rest end": +1 MIN on the
// device or the web app). Its end is what the rest alarm watches (app/service/rest_alarm_watch.h), whatever screen
// shows. Pure.
#include <cstdint>
#include <optional>
#include <string>

#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "routines/model/routine.h"
#include "session/model/live_state.h"

namespace app {

// The rest of a set of the exercise in a session of `routine` (nullptr: none) at `variant_index`: the session's item's,
// else any variant's entry, else the exercise's own; 0 when none is known.
int32_t get_rest_s(const history::TrainingState& state, const routines::Routine* routine, int32_t variant_index,
                   const journal::RecordId& exercise_id);

struct RunningRest {
  journal::RecordId set_id;    // the session's last counted set
  int64_t ends_at_ms = 0;      // its rest's end (session::get_rest_end_ms: +1 MIN's included)
  std::string exercise_name;   // what comes next: the last set's exercise while it has planned sets left, else the
  int32_t set_number = 1;      // routine's next unfinished exercise; its next set
  bool has_next = true;        // false: a routine session with no planned set left (the routine is done)
};

// The board's own live state decision (session::decide_live_state) over the training state.
session::LiveState decide_live_state(const history::TrainingState& state, int64_t now_ms);

// The running session's rest at now_ms, or none: no running session, no counted set, or a rest that ends at the set. A
// view of decide_live_state: its last set, rest and next.
std::optional<RunningRest> find_running_rest(const history::TrainingState& state, int64_t now_ms);
std::optional<RunningRest> find_running_rest(const history::TrainingState& state, const session::LiveState& live);

}  // namespace app
